#pragma once

#include <stdint.h>

#define BSP_KEY_KEY1 (1U << 0)
#define BSP_KEY_KEY2 (1U << 1)

void bsp_key_init(void);
uint8_t bsp_key_read_raw(void);
