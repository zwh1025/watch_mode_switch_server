#include "tasks.h"

#include "FreeRTOS.h"
#include "app_data.h"
#include "app_heartbeat.h"
#include "app_log.h"
#include "bsp_key.h"
#include "task.h"

void task_key(void* argument) {
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();

    uint8_t stable = bsp_key_read_raw();
    uint8_t candidate = stable;
    uint8_t stable_samples = 0U;
    app_data_set_keys(stable);

    for (;;) {
        app_heartbeat_mark(APP_HB_KEY);

        const uint8_t raw = bsp_key_read_raw();
        if (raw == candidate) {
            if (stable_samples < 3U) {
                ++stable_samples;
            }
        } else {
            candidate = raw;
            stable_samples = 0U;
        }

        if (stable_samples >= 2U && candidate != stable) {
            stable = candidate;
            app_data_set_keys(stable);
            app_log_printf(APP_LOG_INFO, "key changed mask=0x%02X", stable);
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(20U));
    }
}
