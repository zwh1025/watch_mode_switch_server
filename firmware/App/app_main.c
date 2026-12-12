#include "app_main.h"

#include "FreeRTOS.h"
#include "app_config.h"
#include "app_data.h"
#include "app_heartbeat.h"
#include "app_log.h"
#include "bsp_adc.h"
#include "bsp_delay.h"
#include "bsp_key.h"
#include "bsp_lcd.h"
#include "bsp_led.h"
#include "bsp_rtc.h"
#include "bsp_uart.h"
#include "bsp_watchdog.h"
#include "task.h"
#include "tasks.h"

static void create_task(TaskFunction_t function, const char* name, uint16_t stack,
                        UBaseType_t priority) {
    BaseType_t result = xTaskCreate(function, name, stack, NULL, priority, NULL);
    if (result != pdPASS) {
        app_log_printf(APP_LOG_ERROR, "task create failed: %s", name);
    }
}

void app_main(void) {
    bsp_delay_init();
    bsp_uart_init(115200U);
    app_log_init();

    app_log_printf(APP_LOG_INFO, "STM32 health watch fw=%s", APP_FIRMWARE_VERSION);
    app_log_printf(APP_LOG_INFO, "device=%s", APP_DEVICE_ID);

    bsp_led_init();
    bsp_led_set(BSP_LED_BLUE);

    bsp_key_init();
    bsp_adc_init();

    const int rtc_status = bsp_rtc_init();
    if (rtc_status < 0) {
        app_log_printf(APP_LOG_WARN, "RTC init failed, time will be unavailable");
    } else if (rtc_status > 0) {
        app_log_printf(APP_LOG_WARN, "RTC LSE failed, using LSI fallback");
    }

    bsp_lcd_init();
    app_log_printf(APP_LOG_INFO, "LCD init done");

    bsp_watchdog_init(APP_WATCHDOG_TIMEOUT_MS);
    app_data_init();
    app_heartbeat_init();

    create_task(task_watchdog, "wdg", APP_TASK_STACK_WATCHDOG,
                APP_TASK_PRIORITY_WATCHDOG);
    create_task(task_sensor, "sensor", APP_TASK_STACK_SENSOR,
                APP_TASK_PRIORITY_SENSOR);
    create_task(task_key, "key", APP_TASK_STACK_KEY, APP_TASK_PRIORITY_KEY);
    create_task(task_display, "display", APP_TASK_STACK_DISPLAY,
                APP_TASK_PRIORITY_DISPLAY);
    create_task(task_led, "led", APP_TASK_STACK_LED, APP_TASK_PRIORITY_LED);

    app_log_printf(APP_LOG_INFO, "tasks created, starting scheduler");
}
