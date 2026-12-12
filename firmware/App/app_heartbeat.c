#include "app_heartbeat.h"

#include "FreeRTOS.h"
#include "task.h"

static volatile uint32_t g_last_tick[APP_HB_COUNT];

void app_heartbeat_init(void) {
    const TickType_t now = xTaskGetTickCount();
    for (uint32_t i = 0U; i < APP_HB_COUNT; ++i) {
        g_last_tick[i] = (uint32_t)now;
    }
}

void app_heartbeat_mark(app_heartbeat_id_t id) {
    if ((uint32_t)id < APP_HB_COUNT) {
        g_last_tick[id] = (uint32_t)xTaskGetTickCount();
    }
}

uint8_t app_heartbeat_all_alive(uint32_t max_age_ms) {
    const uint32_t now = (uint32_t)xTaskGetTickCount();
    const uint32_t max_age_ticks = pdMS_TO_TICKS(max_age_ms);
    uint8_t all_alive = 1U;

    taskENTER_CRITICAL();
    for (uint32_t i = 0U; i < APP_HB_COUNT; ++i) {
        if ((uint32_t)(now - g_last_tick[i]) > max_age_ticks) {
            all_alive = 0U;
            break;
        }
    }
    taskEXIT_CRITICAL();

    return all_alive;
}
