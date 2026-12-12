#pragma once

#include <stdint.h>

typedef struct {
    uint32_t uptime_sec;
    int64_t unix_time;
    uint16_t adc_raw;
    uint8_t heart_rate;
    uint8_t battery;
    uint8_t key_bits;
    uint8_t mode; /* 0=NORMAL, 1=CARE, 2=BOOST */
    uint32_t report_seq;
} app_data_t;

void app_data_init(void);
void app_data_snapshot(app_data_t* out);
void app_data_set_sensor(uint16_t adc_raw, uint8_t heart_rate, uint8_t battery,
                         int64_t unix_time);
void app_data_set_keys(uint8_t key_bits);
void app_data_set_mode(uint8_t mode);
