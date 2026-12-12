#pragma once

#include <stdint.h>

typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    uint8_t weekday; /* 1=Monday ... 7=Sunday */
} bsp_datetime_t;

/* Returns 0 on success, -1 if neither LSE nor LSI can drive the RTC. */
int bsp_rtc_init(void);
uint32_t bsp_rtc_get_counter(void);
void bsp_rtc_set_counter(uint32_t counter);
void bsp_rtc_get_datetime(bsp_datetime_t* out);
