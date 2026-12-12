#pragma once

#include <stdarg.h>

typedef enum {
    APP_LOG_ERROR = 0,
    APP_LOG_WARN = 1,
    APP_LOG_INFO = 2,
    APP_LOG_DEBUG = 3
} app_log_level_t;

void app_log_init(void);
void app_log_printf(app_log_level_t level, const char* format, ...);
void app_log_raw(const char* text);
