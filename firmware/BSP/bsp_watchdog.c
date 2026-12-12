#include "bsp_watchdog.h"

#include "stm32f10x.h"

void bsp_watchdog_init(uint32_t timeout_ms) {
    /*
     * LSI is nominally 40 kHz. Prescaler 64 -> 625 Hz.
     * reload = timeout_ms * 625 / 1000.
     */
    uint32_t reload = (timeout_ms * 625U) / 1000U;
    if (reload > 0xFFFU) {
        reload = 0xFFFU;
    }
    if (reload == 0U) {
        reload = 1U;
    }

    IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable);
    IWDG_SetPrescaler(IWDG_Prescaler_64);
    IWDG_SetReload((uint16_t)reload);
    IWDG_ReloadCounter();
    IWDG_Enable();
}

void bsp_watchdog_feed(void) {
    IWDG_ReloadCounter();
}
