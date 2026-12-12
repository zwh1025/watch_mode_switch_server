#include "tasks.h"

#include "FreeRTOS.h"
#include "app_heartbeat.h"
#include "bsp_led.h"
#include "task.h"

void task_led(void* argument) {
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();

    for (;;) {
        app_heartbeat_mark(APP_HB_LED);
        bsp_led_set(BSP_LED_GREEN);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(100U));
        bsp_led_off();
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(900U));
    }
}
