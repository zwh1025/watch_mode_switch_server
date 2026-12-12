#pragma once

#include <stdint.h>

#define BSP_LED_RED    (1U << 0)
#define BSP_LED_GREEN  (1U << 1)
#define BSP_LED_BLUE   (1U << 2)

void bsp_led_init(void);
void bsp_led_set(uint8_t mask);
void bsp_led_off(void);
