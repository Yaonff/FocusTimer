#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "sc7a20h.h"
#include "orientation.h"
#include "timer_model.h"

static int s_token;
static uint8_t s_registers[256], s_writes[32][2];
static unsigned s_operations, s_write_count, s_bursts, s_fail_at;
static int s_corrupt_register;
static bool s_reserved_noise;
#define DEVICE ((i2c_master_dev_handle_t)&s_token)

static void reset_bus(void)
{
    memset(s_registers, 0, sizeof(s_registers));
    s_registers[0x0F] = 0x11;
    s_registers[0x70] = 0x28;
    s_operations = s_write_count = s_bursts = s_fail_at = 0;
    s_corrupt_register = -1;
    s_reserved_noise = false;
}

esp_err_t i2c_master_transmit(i2c_master_dev_handle_t device, const uint8_t *data,
                             size_t length, int timeout_ms)
{
    assert(device == DEVICE && length == 2 && timeout_ms == 100);
    if (++s_operations == s_fail_at) { return ESP_ERR_TIMEOUT; }
    assert(s_write_count < 32);
    s_writes[s_write_count][0] = data[0];
    s_writes[s_write_count++][1] = data[1];
    s_registers[data[0]] = data[1];
    return ESP_OK;
}

esp_err_t i2c_master_transmit_receive(i2c_master_dev_handle_t device,
                                     const uint8_t *data, size_t length,
                                     uint8_t *out, size_t count, int timeout_ms)
{
    assert(device == DEVICE && length == 1 && timeout_ms == 100);
    if (++s_operations == s_fail_at) {
        out[0] = 0xAA; /* A failed transfer may leave partial data. */
        return ESP_ERR_TIMEOUT;
    }
    if (count == 6) {
        assert(data[0] == 0xA8); /* No auto-increment would repeat X_L. */
        memcpy(out, s_registers + 0x28, 6);
        ++s_bursts;
    } else {
        assert(count == 1);
        out[0] = s_registers[data[0]];
        if (data[0] == s_corrupt_register) { out[0] ^= 0x80; }
        if (s_reserved_noise) {
            if (data[0] == 0x1F) { out[0] |= 0x8C; }
            if (data[0] == 0x21) { out[0] |= 0x80; }
            if (data[0] == 0x22) { out[0] |= 0x08; }
            if (data[0] == 0x24) { out[0] |= 0x10; }
        }
    }
    return ESP_OK;
}

static void identify_and_configure(void)
{
    reset_bus();
    sc7a20h_identity_t identity = {0};
    assert(sc7a20h_identify(DEVICE, &identity) == ESP_OK);
    assert(identity.who_am_i == 0x11 && identity.version == 0x28);
    s_registers[0x0F] = 0x3F;
    assert(sc7a20h_identify(DEVICE, &identity) == ESP_ERR_INVALID_RESPONSE);
    s_registers[0x0F] = 0x11; s_registers[0x70] = 0;
    assert(sc7a20h_identify(DEVICE, &identity) == ESP_ERR_INVALID_RESPONSE);
    reset_bus();
    s_reserved_noise = true;
    assert(sc7a20h_configure(DEVICE) == ESP_OK);
    assert(s_writes[0][0] == 0x20 && s_writes[0][1] == 0);
    assert(s_registers[0x20] == 0 && s_registers[0x22] == 0);
    assert(s_registers[0x1F] == 0 && s_registers[0x21] == 0);
    assert(s_registers[0x23] == 0x80 && s_registers[0x24] == 0);
    assert(s_registers[0x25] == 0 && s_registers[0x2E] == 0);
    assert(sc7a20h_start(DEVICE) == ESP_OK);
    assert(s_registers[0x22] == 0x10); /* INT1 DRDY only, not CLICK/AOI. */
    assert(s_registers[0x20] == 0x57); /* 100Hz, normal, XYZ. */
    assert(s_write_count == 10);
    puts("PASS SC7A20H dual-register identity, power-down setup, BDU, INT1 DRDY and 100Hz start");
}

static void errors_do_not_publish_partial_samples(void)
{
    reset_bus();
    sc7a20h_sample_t sample = {11, 22, 33};
    sc7a20h_identity_t identity = {0xCC, 0xDD};
    assert(sc7a20h_identify(NULL, &identity) == ESP_ERR_INVALID_ARG);
    assert(sc7a20h_identify(DEVICE, NULL) == ESP_ERR_INVALID_ARG);
    assert(sc7a20h_configure(NULL) == ESP_ERR_INVALID_ARG);
    assert(sc7a20h_start(NULL) == ESP_ERR_INVALID_ARG);
    assert(sc7a20h_read_sample(NULL, &sample) == ESP_ERR_INVALID_ARG);
    assert(sc7a20h_read_sample(DEVICE, NULL) == ESP_ERR_INVALID_ARG);
    assert(s_operations == 0);
    s_fail_at = 2;
    assert(sc7a20h_identify(DEVICE, &identity) == ESP_ERR_TIMEOUT);
    assert(identity.who_am_i == 0xCC && identity.version == 0xDD);
    reset_bus();
    assert(sc7a20h_read_sample(DEVICE, &sample) == ESP_ERR_NOT_FINISHED);
    assert(s_bursts == 0 && sample.x_mg == 11);
    for (unsigned failure = 1; failure <= 2; ++failure) {
        reset_bus(); s_registers[0x27] = 0x08; s_fail_at = failure;
        assert(sc7a20h_read_sample(DEVICE, &sample) == ESP_ERR_TIMEOUT);
        assert(sample.x_mg == 11 && sample.y_mg == 22 && sample.z_mg == 33);
    }
    reset_bus(); s_fail_at = 1;
    assert(sc7a20h_configure(DEVICE) == ESP_ERR_TIMEOUT && s_write_count == 0);
    reset_bus(); s_corrupt_register = 0x23;
    assert(sc7a20h_configure(DEVICE) == ESP_ERR_INVALID_RESPONSE);
    assert(s_registers[0x20] == 0 && s_registers[0x22] == 0);
    reset_bus(); s_fail_at = 1;
    assert(sc7a20h_start(DEVICE) == ESP_ERR_TIMEOUT && s_registers[0x20] == 0);
    puts("PASS SC7A20H errors, wrong IDs, readback mismatch and no-data preserve valid output");
}

static void datasheet_vectors_decode_into_mg(void)
{
    const struct { uint8_t bytes[6]; int16_t x, y, z; } cases[] = {
        {{0x00,0x40, 0x00,0xC0, 0x00,0x20}, 1000,-1000,500},
        {{0x00,0xE0, 0xF0,0x7F, 0x00,0x80}, -500,1999,-2000},
        {{0x1F,0x00, 0xFF,0xFF, 0x0F,0x00}, 1,-1,0},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        reset_bus(); s_registers[0x27] = 0x08;
        memcpy(s_registers + 0x28, cases[i].bytes, 6);
        sc7a20h_sample_t sample = {0};
        assert(sc7a20h_read_sample(DEVICE, &sample) == ESP_OK && s_bursts == 1);
        assert(sample.x_mg == cases[i].x && sample.y_mg == cases[i].y && sample.z_mg == cases[i].z);
    }
    puts("PASS SC7A20H datasheet +/-1g, +/-0.5g, signed limits and ignored low nibble");
}

/* Register bytes, not pre-converted mg: exercise the new driver boundary. */
static const uint8_t s_faces[7][6] = {
    {0x40,0x2D,0x40,0x2D,0,0},
    {0,0x40,0,0,0,0}, {0,0xC0,0,0,0,0},
    {0,0,0,0x40,0,0}, {0,0,0,0xC0,0,0},
    {0,0,0,0,0,0x40}, {0,0,0,0,0,0xC0},
};

static void feed(timer_model_t *timer, orientation_filter_t *filter,
                 orientation_t face, int64_t start, int64_t duration)
{
    for (int64_t t = start; t <= start + duration; t += 10000) {
        s_registers[0x27] = 0x08;
        memcpy(s_registers + 0x28, s_faces[face], 6);
        sc7a20h_sample_t sample = {0};
        assert(sc7a20h_read_sample(DEVICE, &sample) == ESP_OK);
        (void)orientation_filter_update_mg(filter, sample.x_mg, sample.y_mg, sample.z_mg, t);
        const orientation_state_t state = orientation_filter_get_state(filter);
        if (timer_model_tick(timer, t)) { timer_model_beep_queued(timer); }
        (void)timer_model_observe(timer, &state, t, t);
    }
}

static void register_samples_preserve_existing_timer_rules(void)
{
    reset_bus();
    for (int face = 1; face <= 6; ++face) {
        s_registers[0x27] = 0x08;
        memcpy(s_registers + 0x28, s_faces[face], 6);
        sc7a20h_sample_t sample;
        assert(sc7a20h_read_sample(DEVICE, &sample) == ESP_OK);
        assert(orientation_classify_mg(sample.x_mg, sample.y_mg, sample.z_mg) == (orientation_t)face);
    }
    timer_model_t timer;
    orientation_filter_t filter;
    timer_model_init(&timer); orientation_filter_reset(&filter);
    feed(&timer, &filter, ORIENTATION_Y_POS, 1000000, 1000000);
    assert(timer.view.selected_side == 0 && timer.view.remaining_seconds == 120);
    const int64_t deadline = timer.deadline_us;
    feed(&timer, &filter, ORIENTATION_Z_NEG, 2010000, 350000);
    assert(timer.view.screen_off && timer.view.state == APP_VIEW_RUNNING && timer.deadline_us == deadline);
    feed(&timer, &filter, ORIENTATION_X_POS, 2370000, 400000);
    assert(timer.view.selected_side == 0 && timer.deadline_us == deadline);
    feed(&timer, &filter, ORIENTATION_Z_POS, 2780000, 350000);
    assert(timer.view.state == APP_VIEW_PAUSED && !timer.view.screen_off && timer.view.selected_side == 0);
    feed(&timer, &filter, ORIENTATION_Y_POS, 3140000, 1000000);
    assert(timer.view.state == APP_VIEW_RUNNING && timer.deadline_us == 123010000);
    feed(&timer, &filter, ORIENTATION_X_POS, 4150000, 1000000);
    assert(timer.view.selected_side == 1 && timer.deadline_us == 605150000);
    assert(timer.completed_count == 0);
    assert(timer_model_tick(&timer, 605150000));
    timer_model_beep_queued(&timer);
    assert(!timer_model_tick(&timer, 999000000));
    assert(timer.completed_count == 1 && timer.completed_seconds == 600);
    puts("PASS SC7A20H register bytes -> six directions -> dark running -> pause -> switch -> complete once");
}

int main(void)
{
    identify_and_configure();
    errors_do_not_publish_partial_samples();
    datasheet_vectors_decode_into_mg();
    register_samples_preserve_existing_timer_rules();
    return 0;
}
