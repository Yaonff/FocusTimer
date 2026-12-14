#include "freertos/queue.h"
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

struct host_queue {
    UBaseType_t capacity, item_size, head, count;
    unsigned char *data;
};
static bool s_fail_next_create;
static QueueHandle_t s_bus;
static void (*s_receive_hook)(QueueHandle_t, TickType_t);

void host_set_receive_hook(void (*hook)(QueueHandle_t, TickType_t)) { s_receive_hook = hook; }

void host_fail_next_queue_create(void) { s_fail_next_create = true; }
UBaseType_t host_bus_count(void) { return s_bus->count; }

QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t item_size)
{
    if (s_fail_next_create) {
        s_fail_next_create = false;
        return NULL;
    }
    QueueHandle_t queue = calloc(1, sizeof(*queue));
    if (queue == NULL) { return NULL; }
    queue->data = calloc(length, item_size);
    if (queue->data == NULL) { free(queue); return NULL; }
    queue->capacity = length;
    queue->item_size = item_size;
    if (length == 8u) { s_bus = queue; }
    return queue;
}

BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait)
{
    (void)wait; /* No scheduler or real blocking is emulated by host tests. */
    if (queue->count == queue->capacity) { return pdFALSE; }
    const UBaseType_t tail = (queue->head + queue->count) % queue->capacity;
    memcpy(queue->data + tail * queue->item_size, item, queue->item_size);
    ++queue->count;
    return pdPASS;
}

BaseType_t xQueuePeek(QueueHandle_t queue, void *item, TickType_t wait)
{
    (void)wait;
    if (queue->count == 0) { return pdFALSE; }
    memcpy(item, queue->data + queue->head * queue->item_size, queue->item_size);
    return pdTRUE;
}

BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t wait)
{
    if (s_receive_hook != NULL) { s_receive_hook(queue, wait); }
    if (xQueuePeek(queue, item, wait) != pdTRUE) { return pdFALSE; }
    queue->head = (queue->head + 1) % queue->capacity;
    --queue->count;
    return pdTRUE;
}

BaseType_t xQueueOverwrite(QueueHandle_t queue, const void *item)
{
    if (queue->capacity != 1) { return pdFALSE; }
    queue->head = 0;
    queue->count = 1;
    memcpy(queue->data, item, queue->item_size);
    return pdPASS;
}

UBaseType_t uxQueueMessagesWaiting(QueueHandle_t queue) { return queue->count; }
void vQueueDelete(QueueHandle_t queue) { free(queue->data); free(queue); }
