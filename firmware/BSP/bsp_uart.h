#pragma once

#include <stddef.h>
#include <stdint.h>

void bsp_uart_init(uint32_t baudrate);

/* Non-blocking transmit: copies into a ring buffer, returns bytes accepted. */
size_t bsp_uart_write(const uint8_t* data, size_t length);
size_t bsp_uart_read(uint8_t* data, size_t max_length);

uint32_t bsp_uart_tx_dropped(void);
uint32_t bsp_uart_rx_dropped(void);
