#include "FreeRTOS.h"
#include "app_log.h"
#include "bsp_led.h"
#include "stm32f10x.h"
#include "task.h"

#include <stdio.h>

void vAssertCalled(const char* file, int line) {
    char message[128];
    snprintf(message, sizeof(message), "ASSERT %s:%d\r\n", file, line);
    app_log_raw(message);
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

void vApplicationStackOverflowHook(TaskHandle_t task, char* task_name) {
    (void)task;
    app_log_raw("STACK OVERFLOW ");
    app_log_raw(task_name != NULL ? task_name : "?");
    app_log_raw("\r\n");
    bsp_led_set(BSP_LED_RED);
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

void vApplicationMallocFailedHook(void) {
    app_log_raw("MALLOC FAILED\r\n");
    bsp_led_set(BSP_LED_RED);
    taskDISABLE_INTERRUPTS();
    for (;;) {
    }
}

void vApplicationIdleHook(void) {
    __WFI();
}
