#pragma once

#include <stdint.h>

void bsp_adc_init(void);
uint16_t bsp_adc_read_raw(uint8_t channel);
uint16_t bsp_adc_read_pot_raw(void);
uint8_t bsp_adc_raw_to_heart_rate(uint16_t raw);
uint8_t bsp_adc_read_heart_rate(void);
