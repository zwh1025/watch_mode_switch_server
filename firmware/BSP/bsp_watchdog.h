#pragma once

#include <stdint.h>

void bsp_watchdog_init(uint32_t timeout_ms);
void bsp_watchdog_feed(void);
