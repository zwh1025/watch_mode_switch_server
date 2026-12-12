#pragma once

#include <stdint.h>

void bsp_delay_init(void);
void bsp_delay_us(uint32_t microseconds);
void bsp_delay_ms(uint32_t milliseconds);
