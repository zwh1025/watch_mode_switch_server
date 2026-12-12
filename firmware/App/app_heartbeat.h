#pragma once

#include <stdint.h>

typedef enum {
    APP_HB_SENSOR = 0,
    APP_HB_KEY,
    APP_HB_DISPLAY,
    APP_HB_LED,
    APP_HB_WATCHDOG,
    APP_HB_COUNT
} app_heartbeat_id_t;

void app_heartbeat_init(void);
void app_heartbeat_mark(app_heartbeat_id_t id);
uint8_t app_heartbeat_all_alive(uint32_t max_age_ms);
