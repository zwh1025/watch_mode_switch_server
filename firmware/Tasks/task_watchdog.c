#include "tasks.h"

#include "FreeRTOS.h"
#include "app_config.h"
#include "app_heartbeat.h"
#include "app_log.h"
#include "bsp_led.h"
#include "bsp_watchdog.h"
#include "task.h"

void task_watchdog(void* argument) {
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();

    for (;;) {
        app_heartbeat_mark(APP_HB_WATCHDOG);

        if (app_heartbeat_all_alive(APP_HEARTBEAT_STALE_MS) != 0U) {
            bsp_watchdog_feed();
        } else {
            app_log_printf(APP_LOG_ERROR, "watchdog: task heartbeat stale");
            bsp_led_set(BSP_LED_RED);
            /* Do not feed IWDG: the MCU will reset after the watchdog timeout. */
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(1000U));
    }
}
