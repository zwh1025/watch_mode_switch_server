#include "app_log.h"

#include <stdio.h>
#include <string.h>

#include "FreeRTOS.h"
#include "app_config.h"
#include "bsp_uart.h"
#include "semphr.h"
#include "task.h"

static SemaphoreHandle_t g_log_mutex;

static const char* level_prefix(app_log_level_t level) {
    switch (level) {
        case APP_LOG_ERROR:
            return "[E] ";
        case APP_LOG_WARN:
            return "[W] ";
        case APP_LOG_INFO:
            return "[I] ";
        case APP_LOG_DEBUG:
            return "[D] ";
    }
    return "[?] ";
}

void app_log_init(void) {
    g_log_mutex = xSemaphoreCreateMutex();
}

void app_log_raw(const char* text) {
    if (text == NULL) {
        return;
    }
    (void)bsp_uart_write((const uint8_t*)text, strlen(text));
}

void app_log_printf(app_log_level_t level, const char* format, ...) {
    if ((int)level > APP_LOG_LEVEL || format == NULL) {
        return;
    }

    char message[192];
    int offset = snprintf(message, sizeof(message), "%s", level_prefix(level));
    if (offset < 0) {
        return;
    }

    va_list args;
    va_start(args, format);
    const int written = vsnprintf(message + offset, sizeof(message) - (size_t)offset, format, args);
    va_end(args);
    if (written < 0) {
        return;
    }

    size_t length = strlen(message);
    if (length < sizeof(message) - 2U) {
        message[length++] = '\r';
        message[length++] = '\n';
        message[length] = '\0';
    }

    const BaseType_t scheduler_state = xTaskGetSchedulerState();
    if (g_log_mutex != NULL && scheduler_state != taskSCHEDULER_NOT_STARTED) {
        (void)xSemaphoreTake(g_log_mutex, portMAX_DELAY);
    }
    (void)bsp_uart_write((const uint8_t*)message, length);
    if (g_log_mutex != NULL && scheduler_state != taskSCHEDULER_NOT_STARTED) {
        (void)xSemaphoreGive(g_log_mutex);
    }
}
