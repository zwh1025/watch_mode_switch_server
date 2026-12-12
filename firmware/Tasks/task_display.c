#include "tasks.h"

#include <stdio.h>

#include "FreeRTOS.h"
#include "app_config.h"
#include "app_data.h"
#include "app_heartbeat.h"
#include "bsp_lcd.h"
#include "bsp_rtc.h"
#include "task.h"

static const char* mode_text(uint8_t mode) {
    switch (mode) {
        case 1U:
            return "CARE";
        case 2U:
            return "BOOST";
        default:
            return "NORMAL";
    }
}

static const char* key_text(uint8_t keys) {
    if (keys == 0U) {
        return "-";
    }
    if (keys == 3U) {
        return "K1+K2";
    }
    if ((keys & 1U) != 0U) {
        return "K1";
    }
    return "K2";
}

void task_display(void* argument) {
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();
    char line[48];

    bsp_lcd_clear(BSP_LCD_BLACK);
    bsp_lcd_draw_string(8U, 8U, "STM32 HEALTH WATCH", BSP_LCD_CYAN, BSP_LCD_BLACK, 1U);
    bsp_lcd_draw_string(8U, 24U, "M3 BRING-UP", BSP_LCD_GRAY, BSP_LCD_BLACK, 1U);
    bsp_lcd_fill_rect(8U, 42U, 224U, 2U, BSP_LCD_DARK);

    for (;;) {
        app_heartbeat_mark(APP_HB_DISPLAY);

        app_data_t data;
        app_data_snapshot(&data);
        bsp_datetime_t date_time;
        bsp_rtc_get_datetime(&date_time);

        if (data.unix_time > 0) {
            (void)snprintf(line, sizeof(line), "TIME %02u:%02u:%02u",
                           (unsigned)date_time.hour, (unsigned)date_time.minute,
                           (unsigned)date_time.second);
        } else {
            (void)snprintf(line, sizeof(line), "TIME --:--:--");
        }
        bsp_lcd_draw_string(8U, 58U, line, BSP_LCD_WHITE, BSP_LCD_BLACK, 2U);

        (void)snprintf(line, sizeof(line), "DATE %04u-%02u-%02u",
                       (unsigned)date_time.year, (unsigned)date_time.month,
                       (unsigned)date_time.day);
        bsp_lcd_draw_string(8U, 88U, line, BSP_LCD_GRAY, BSP_LCD_BLACK, 1U);

        bsp_lcd_fill_rect(8U, 108U, 224U, 1U, BSP_LCD_DARK);

        (void)snprintf(line, sizeof(line), "HR   %3u bpm", (unsigned)data.heart_rate);
        bsp_lcd_draw_string(8U, 124U, line, BSP_LCD_GREEN, BSP_LCD_BLACK, 2U);

        (void)snprintf(line, sizeof(line), "ADC  %4u", (unsigned)data.adc_raw);
        bsp_lcd_draw_string(8U, 154U, line, BSP_LCD_WHITE, BSP_LCD_BLACK, 1U);

        (void)snprintf(line, sizeof(line), "BAT  %3u%%", (unsigned)data.battery);
        bsp_lcd_draw_string(8U, 174U, line, BSP_LCD_YELLOW, BSP_LCD_BLACK, 1U);

        (void)snprintf(line, sizeof(line), "KEY  %-5s", key_text(data.key_bits));
        bsp_lcd_draw_string(8U, 194U, line, BSP_LCD_WHITE, BSP_LCD_BLACK, 1U);

        bsp_lcd_fill_rect(8U, 216U, 224U, 1U, BSP_LCD_DARK);

        (void)snprintf(line, sizeof(line), "FW   %s", APP_FIRMWARE_VERSION);
        bsp_lcd_draw_string(8U, 232U, line, BSP_LCD_GRAY, BSP_LCD_BLACK, 1U);

        (void)snprintf(line, sizeof(line), "MODE %s", mode_text(data.mode));
        bsp_lcd_draw_string(8U, 252U, line, BSP_LCD_MAGENTA, BSP_LCD_BLACK, 1U);

        (void)snprintf(line, sizeof(line), "UP   %lu s", (unsigned long)(xTaskGetTickCount() / configTICK_RATE_HZ));
        bsp_lcd_draw_string(8U, 272U, line, BSP_LCD_GRAY, BSP_LCD_BLACK, 1U);

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(200U));
    }
}
