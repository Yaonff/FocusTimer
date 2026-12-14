#include "ble_service.h"

#include <inttypes.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "focus_protocol.h"
#include "focus_stats.h"
#include "freertos/FreeRTOS.h"
#include "host/ble_att.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_hs_mbuf.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "os/os_mbuf.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define DEVICE_NAME "FocusTimer-ESP32"
#define SYNC_INTERVAL_US 10000000LL
#define SYNC_TIMEOUT_MS 15000
#define MIN_PUSH_MTU 27
#define FOCUS_UUID(suffix) BLE_UUID128_INIT(0xbb, 0x5a, 0x03, 0xac, 0x9e, 0xec, 0x19, 0xa2, \
                                          0x4a, 0x43, 0x71, 0x4d, suffix, 0x10, 0x31, 0xf0)

static const char *TAG = "focus_ble";
static const ble_uuid128_t service_uuid = FOCUS_UUID(0x00);
static const ble_uuid128_t snapshot_uuid = FOCUS_UUID(0x01);
static const ble_uuid128_t ack_uuid = FOCUS_UUID(0x02);
static const ble_uuid128_t confirm_uuid = FOCUS_UUID(0x03);
static const ble_uuid128_t push_uuid = FOCUS_UUID(0x04);

/* Only status crosses tasks. GAP, GATT, callouts and protocol belong to the host. */
static portMUX_TYPE s_status_lock = portMUX_INITIALIZER_UNLOCKED;
static app_ble_state_t s_state = APP_BLE_OFF;
static bool s_started;
static uint16_t connection = BLE_HS_CONN_HANDLE_NONE;
static uint16_t push_handle;
static uint8_t own_addr_type;
static bool subscribed;
static bool ready;
static uint32_t last_revision;
static int64_t last_push_us;
static focus_protocol_t protocol;
static struct ble_npl_callout poll_timer;
static struct ble_npl_callout sync_timeout;

static void set_state(app_ble_state_t state)
{
    portENTER_CRITICAL(&s_status_lock);
    s_state = state;
    portEXIT_CRITICAL(&s_status_lock);
}

app_ble_state_t ble_service_get_state(void)
{
    portENTER_CRITICAL(&s_status_lock);
    const app_ble_state_t state = s_state;
    portEXIT_CRITICAL(&s_status_lock);
    return state;
}

static void arm_timeout(void)
{
    ble_npl_callout_reset(&sync_timeout, ble_npl_time_ms_to_ticks32(SYNC_TIMEOUT_MS));
}

static int access_characteristic(uint16_t conn_handle, uint16_t attr_handle,
                                 struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)attr_handle;
    (void)arg;
    if (conn_handle != connection) { return BLE_ATT_ERR_UNLIKELY; }
    const ble_uuid_t *uuid = ctxt->chr->uuid;
    if (ble_uuid_cmp(uuid, &snapshot_uuid.u) == 0) {
        if (protocol.phase == FOCUS_SYNC_IDLE) {
            focus_record_t record;
            if (focus_stats_get(&record) != ESP_OK) { return BLE_ATT_ERR_UNLIKELY; }
            focus_protocol_begin(&protocol, &record, false);
            arm_timeout();
        }
        return os_mbuf_append(ctxt->om, protocol.snapshot, sizeof(protocol.snapshot)) == 0
            ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (ble_uuid_cmp(uuid, &ack_uuid.u) == 0) {
        uint8_t identity[FOCUS_IDENTITY_SIZE];
        if (OS_MBUF_PKTLEN(ctxt->om) != sizeof(identity)) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        if (os_mbuf_copydata(ctxt->om, 0, sizeof(identity), identity) != 0 ||
            !focus_protocol_ack(&protocol, identity, sizeof(identity))) {
            ESP_LOGW(TAG, "ACK rejected: snapshot identity or phase does not match");
            return BLE_ATT_ERR_UNLIKELY;
        }
        ESP_LOGI(TAG, "Phone ACK received");
        return 0;
    }
    if (ble_uuid_cmp(uuid, &confirm_uuid.u) == 0) {
        if (os_mbuf_append(ctxt->om, protocol.confirmation, sizeof(protocol.confirmation)) != 0) {
            return BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        if (focus_protocol_confirm_read(&protocol)) {
            ble_npl_callout_stop(&sync_timeout);
            set_state(APP_BLE_SYNCED);
            ESP_LOGI(TAG, "Confirmation read by phone: sync complete");
        }
        return 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def services[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &service_uuid.u,
        .characteristics = (const struct ble_gatt_chr_def[]) {
            {.uuid = &snapshot_uuid.u, .access_cb = access_characteristic, .flags = BLE_GATT_CHR_F_READ},
            {.uuid = &ack_uuid.u, .access_cb = access_characteristic, .flags = BLE_GATT_CHR_F_WRITE},
            {.uuid = &confirm_uuid.u, .access_cb = access_characteristic, .flags = BLE_GATT_CHR_F_READ},
            {.uuid = &push_uuid.u, .access_cb = access_characteristic, .flags = BLE_GATT_CHR_F_INDICATE,
             .val_handle = &push_handle},
            {0}
        },
    },
    {0},
};

static int indicate(size_t length)
{
    struct os_mbuf *packet = ble_hs_mbuf_from_flat(protocol.snapshot, length);
    return packet == NULL ? BLE_HS_ENOMEM
        : ble_gatts_indicate_custom(connection, push_handle, packet);
}

static void update_readiness(void)
{
    const bool next = connection != BLE_HS_CONN_HANDLE_NONE && subscribed &&
                      ble_att_mtu(connection) >= MIN_PUSH_MTU;
    if (next == ready) { return; }
    ready = next;
    if (ready) {
        last_revision = 0;
        last_push_us = 0;
        set_state(APP_BLE_READY);
        ble_npl_callout_reset(&poll_timer, ble_npl_time_ms_to_ticks32(100));
        ESP_LOGI(TAG, "Phone ready: subscribed, MTU=%u", (unsigned)ble_att_mtu(connection));
    } else {
        ble_npl_callout_stop(&poll_timer);
        if (connection != BLE_HS_CONN_HANDLE_NONE) { set_state(APP_BLE_CONNECTED); }
    }
}

static void abort_link(const char *reason)
{
    ESP_LOGW(TAG, "%s; disconnecting before retry", reason);
    const int rc = ble_gap_terminate(connection, BLE_ERR_REM_USER_CONN_TERM);
    if (rc != 0) {
        ESP_LOGW(TAG, "Disconnect request failed: rc=%d", rc);
        /* Keep this round frozen until the old link has really ended. */
        arm_timeout();
    }
}

static void on_poll(struct ble_npl_event *event)
{
    (void)event;
    if (!ready) { return; }
    ble_npl_callout_reset(&poll_timer, ble_npl_time_ms_to_ticks32(1000));
    if (protocol.phase != FOCUS_SYNC_IDLE) { return; }
    focus_record_t record;
    if (focus_stats_get(&record) != ESP_OK) { return; }
    const int64_t now = esp_timer_get_time();
    if (record.revision == last_revision && now - last_push_us < SYNC_INTERVAL_US) { return; }
    focus_protocol_begin(&protocol, &record, true);
    arm_timeout();
    if (indicate(FOCUS_IDENTITY_SIZE) != 0) { abort_link("Sync request failed"); return; }
    last_revision = record.revision;
    last_push_us = now;
    set_state(APP_BLE_READY);
    ESP_LOGI(TAG, "Sync request sent: revision=%" PRIu32, record.revision);
}

static void on_timeout(struct ble_npl_event *event)
{
    (void)event;
    if (protocol.phase != FOCUS_SYNC_IDLE) { abort_link("Sync timed out"); }
}

static void on_indication(const struct ble_gap_event *event)
{
    if (!event->notify_tx.indication || event->notify_tx.attr_handle != push_handle ||
        event->notify_tx.conn_handle != connection || protocol.phase == FOCUS_SYNC_IDLE ||
        event->notify_tx.status == 0) { return; }
    if (event->notify_tx.status != BLE_HS_EDONE) { abort_link("Indication failed"); return; }
    if (!focus_protocol_request_confirmed(&protocol)) { return; }
    if (indicate(FOCUS_SNAPSHOT_SIZE) != 0) { abort_link("Snapshot send failed"); return; }
    focus_record_t record;
    (void)focus_record_decode(&record, protocol.snapshot, sizeof(protocol.snapshot));
    ESP_LOGI(TAG, "Snapshot sent: seconds=%" PRIu64 ", count=%" PRIu32,
             record.completed_seconds, record.completed_count);
}

static int on_gap(struct ble_gap_event *event, void *arg);

static void advertise(void)
{
    struct ble_hs_adv_fields fields = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .uuids128 = &service_uuid, .num_uuids128 = 1, .uuids128_is_complete = 1,
    };
    struct ble_hs_adv_fields response = {
        .name = (const uint8_t *)DEVICE_NAME,
        .name_len = sizeof(DEVICE_NAME) - 1, .name_is_complete = 1,
    };
    struct ble_gap_adv_params params = {
        .conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = BLE_GAP_DISC_MODE_GEN,
    };
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc == 0) { rc = ble_gap_adv_rsp_set_fields(&response); }
    if (rc == 0) { rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER, &params, on_gap, NULL); }
    set_state(rc == 0 ? APP_BLE_ADVERTISING : APP_BLE_ERROR);
    if (rc == 0) { ESP_LOGI(TAG, "Advertising as %s", DEVICE_NAME); }
    else { ESP_LOGE(TAG, "Advertising failed: rc=%d", rc); }
}

static void clear_connection(void)
{
    connection = BLE_HS_CONN_HANDLE_NONE;
    subscribed = false;
    ready = false;
    focus_protocol_disconnect(&protocol);
    ble_npl_callout_stop(&poll_timer);
    ble_npl_callout_stop(&sync_timeout);
}

static int on_gap(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            connection = event->connect.conn_handle;
            set_state(APP_BLE_CONNECTED);
            ESP_LOGI(TAG, "Phone connected");
        } else { advertise(); }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        clear_connection();
        ESP_LOGI(TAG, "Phone disconnected; local timer continues");
        advertise();
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (event->subscribe.conn_handle == connection && event->subscribe.attr_handle == push_handle) {
            subscribed = event->subscribe.cur_indicate;
            update_readiness();
        }
        break;
    case BLE_GAP_EVENT_MTU:
        if (event->mtu.conn_handle == connection) { update_readiness(); }
        break;
    case BLE_GAP_EVENT_NOTIFY_TX: on_indication(event); break;
    case BLE_GAP_EVENT_ADV_COMPLETE: advertise(); break;
    default: break;
    }
    return 0;
}

static void on_host_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc == 0) { rc = ble_hs_id_infer_auto(0, &own_addr_type); }
    if (rc == 0) { advertise(); }
    else { set_state(APP_BLE_ERROR); ESP_LOGE(TAG, "BLE address initialization failed: rc=%d", rc); }
}

static void on_host_reset(int reason)
{
    clear_connection();
    set_state(APP_BLE_ERROR);
    ESP_LOGW(TAG, "BLE host reset: %d", reason);
}

static void host_task(void *arg)
{
    (void)arg;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

esp_err_t ble_service_start(void)
{
    if (s_started) { return ESP_ERR_INVALID_STATE; }
    focus_record_t record;
    esp_err_t err = focus_stats_get(&record);
    if (err != ESP_OK) { set_state(APP_BLE_ERROR); return err; }
    focus_protocol_init(&protocol, &record);
    err = nimble_port_init();
    if (err != ESP_OK) { set_state(APP_BLE_ERROR); return err; }
    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_svc_gap_device_name_set(DEVICE_NAME) != 0 || ble_att_set_preferred_mtu(64) != 0 ||
        ble_gatts_count_cfg(services) != 0 || ble_gatts_add_svcs(services) != 0) {
        (void)nimble_port_deinit();
        set_state(APP_BLE_ERROR);
        return ESP_FAIL;
    }
    ble_npl_callout_init(&poll_timer, nimble_port_get_dflt_eventq(), on_poll, NULL);
    ble_npl_callout_init(&sync_timeout, nimble_port_get_dflt_eventq(), on_timeout, NULL);
    ble_hs_cfg.sync_cb = on_host_sync;
    ble_hs_cfg.reset_cb = on_host_reset;
    s_started = true;
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}
