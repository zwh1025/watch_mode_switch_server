#include "bsp_delay.h"

#include "stm32f10x.h"

/*
 * Bring-up delay. The loop is calibrated for the 72 MHz core clock and is
 * only used before the scheduler starts (LCD/RTC reset timing). Tasks must
 * use vTaskDelay/vTaskDelayUntil instead.
 */
void bsp_delay_init(void) {
}

void bsp_delay_us(uint32_t microseconds) {
    if (microseconds == 0U) {
        return;
    }
    volatile uint32_t loops = microseconds * (SystemCoreClock / 1000000U / 4U);
    while (loops-- > 0U) {
    }
}

void bsp_delay_ms(uint32_t milliseconds) {
    while (milliseconds-- > 0U) {
        bsp_delay_us(1000U);
    }
}
