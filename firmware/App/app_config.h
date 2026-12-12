#pragma once

/*
 * Application configuration.
 *
 * Keep secrets (WiFi password, server IP, tokens) out of this file when the
 * firmware moves to M5. Use firmware/App/wifi_config.h (ignored by git) for
 * those values.
 */

#define APP_DEVICE_ID              "watch001"
#define APP_FIRMWARE_VERSION       "0.3.0"

#define APP_LCD_WIDTH              240U
#define APP_LCD_HEIGHT             320U

/* RTC starts here on a fresh backup domain: 2026-01-01 00:00:00 UTC. */
#define APP_RTC_DEFAULT_EPOCH      1767225600L
#define APP_TIMEZONE_OFFSET_SEC    (8L * 3600L)

#define APP_WATCHDOG_TIMEOUT_MS    5000U
#define APP_HEARTBEAT_STALE_MS     3000U

#define APP_LOG_LEVEL              3  /* 0=error, 1=warn, 2=info, 3=debug */

#define APP_TASK_PRIORITY_WATCHDOG 4U
#define APP_TASK_PRIORITY_SENSOR   3U
#define APP_TASK_PRIORITY_KEY      2U
#define APP_TASK_PRIORITY_DISPLAY  1U
#define APP_TASK_PRIORITY_LED      1U

#define APP_TASK_STACK_WATCHDOG    256U
#define APP_TASK_STACK_SENSOR      384U
#define APP_TASK_STACK_KEY         256U
#define APP_TASK_STACK_DISPLAY     512U
#define APP_TASK_STACK_LED         192U

/* Reserved for M5. */
#define APP_WIFI_SSID              ""
#define APP_WIFI_PASSWORD          ""
#define APP_SERVER_HOST            "192.168.1.100"
#define APP_SERVER_PORT            8888U
