#include"app_bus.h"
#include <stddef.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

static QueueHandle_t s_event_queue=NULL;
esp_err_t app_bus_init(void)
{
    if(s_event_queue!=NULL){
        return ESP_ERR_INVALID_STATE;
    }
    //os_queue_create()函数创建一个队列，队列长度为8，每个队列元素的大小为app_event_t结构体的大小
    s_event_queue=xQueueCreate(8,sizeof(app_event_t));
    return s_event_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM;
}
esp_err_t app_bus_post_wait(const app_event_t *event, uint32_t wait_ms)
{
    if (event == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_event_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    TickType_t wait_ticks = pdMS_TO_TICKS(wait_ms);

    /* 非零等待时间不足一个 tick 时，按一个 tick 处理。 */
    if (wait_ms > 0 && wait_ticks == 0) {
        wait_ticks = 1;
    }

    return xQueueSend(s_event_queue, event, wait_ticks) == pdPASS
               ? ESP_OK
               : ESP_ERR_TIMEOUT;
}

esp_err_t app_bus_post(const app_event_t *event)
{
    return app_bus_post_wait(event, 0);
}
esp_err_t app_bus_receive(app_event_t *event)
{
    if(event==NULL){
        return ESP_ERR_INVALID_ARG;
    }
    if(s_event_queue==NULL){
        return ESP_ERR_INVALID_STATE;
    }
    //xQueueReceive()函数从队列中接收事件，如果队列为空，则阻塞等待
    return xQueueReceive(s_event_queue, event, portMAX_DELAY) == pdTRUE
               ? ESP_OK
               : ESP_ERR_TIMEOUT;
}

esp_err_t app_bus_receive_wait(app_event_t *event, uint32_t wait_ms)
{
    if (event == NULL) { return ESP_ERR_INVALID_ARG; }
    if (s_event_queue == NULL) { return ESP_ERR_INVALID_STATE; }
    TickType_t ticks = pdMS_TO_TICKS(wait_ms);
    if (wait_ms > 0 && ticks == 0) { ticks = 1; }
    return xQueueReceive(s_event_queue, event, ticks) == pdTRUE
               ? ESP_OK : ESP_ERR_TIMEOUT;
}
