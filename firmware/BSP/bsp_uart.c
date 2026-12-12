#include "bsp_uart.h"

#include "FreeRTOS.h"
#include "task.h"
#include <stddef.h>

#include "stm32f10x.h"

#define BSP_UART_TX_BUFFER_SIZE 1024U
#define BSP_UART_RX_BUFFER_SIZE 256U

static uint8_t g_tx_buffer[BSP_UART_TX_BUFFER_SIZE];
static volatile uint16_t g_tx_head = 0;
static volatile uint16_t g_tx_tail = 0;
static volatile uint8_t g_tx_busy = 0;
static volatile uint32_t g_tx_dropped = 0;

static uint8_t g_rx_buffer[BSP_UART_RX_BUFFER_SIZE];
static volatile uint16_t g_rx_head = 0;
static volatile uint16_t g_rx_tail = 0;
static volatile uint32_t g_rx_dropped = 0;

static void uart_gpio_init(void) {
    GPIO_InitTypeDef gpio;
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    gpio.GPIO_Pin = GPIO_Pin_9; /* USART1_TX */
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_10; /* USART1_RX */
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &gpio);
}

static void uart_nvic_init(void) {
    NVIC_InitTypeDef nvic;
    nvic.NVIC_IRQChannel = USART1_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 6;
    nvic.NVIC_IRQChannelSubPriority = 0;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);
}

void bsp_uart_init(uint32_t baudrate) {
    USART_InitTypeDef uart;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);
    uart_gpio_init();

    uart.USART_BaudRate = baudrate;
    uart.USART_WordLength = USART_WordLength_8b;
    uart.USART_StopBits = USART_StopBits_1;
    uart.USART_Parity = USART_Parity_No;
    uart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    uart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART1, &uart);

    USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);
    USART_ITConfig(USART1, USART_IT_TXE, DISABLE);
    USART_Cmd(USART1, ENABLE);

    uart_nvic_init();
}

size_t bsp_uart_write(const uint8_t* data, size_t length) {
    if (data == NULL || length == 0U) {
        return 0U;
    }

    size_t accepted = 0U;
    taskENTER_CRITICAL();

    while (accepted < length) {
        const uint16_t next = (uint16_t)((g_tx_head + 1U) % BSP_UART_TX_BUFFER_SIZE);
        if (next == g_tx_tail) {
            g_tx_dropped += (uint32_t)(length - accepted);
            break;
        }
        g_tx_buffer[g_tx_head] = data[accepted];
        g_tx_head = next;
        ++accepted;
    }

    if (!g_tx_busy && g_tx_head != g_tx_tail) {
        g_tx_busy = 1U;
        USART_ITConfig(USART1, USART_IT_TXE, ENABLE);
    }

    taskEXIT_CRITICAL();
    return accepted;
}

size_t bsp_uart_read(uint8_t* data, size_t max_length) {
    if (data == NULL || max_length == 0U) {
        return 0U;
    }

    size_t count = 0U;
    taskENTER_CRITICAL();
    while (count < max_length && g_rx_tail != g_rx_head) {
        data[count++] = g_rx_buffer[g_rx_tail];
        g_rx_tail = (uint16_t)((g_rx_tail + 1U) % BSP_UART_RX_BUFFER_SIZE);
    }
    taskEXIT_CRITICAL();
    return count;
}

uint32_t bsp_uart_tx_dropped(void) {
    return g_tx_dropped;
}

uint32_t bsp_uart_rx_dropped(void) {
    return g_rx_dropped;
}

void USART1_IRQHandler(void) {
    if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET) {
        const uint8_t byte = (uint8_t)(USART_ReceiveData(USART1) & 0xFFU);
        const uint16_t next = (uint16_t)((g_rx_head + 1U) % BSP_UART_RX_BUFFER_SIZE);
        if (next == g_rx_tail) {
            ++g_rx_dropped;
        } else {
            g_rx_buffer[g_rx_head] = byte;
            g_rx_head = next;
        }
    }

    if (USART_GetITStatus(USART1, USART_IT_TXE) != RESET) {
        if (g_tx_tail != g_tx_head) {
            USART_SendData(USART1, g_tx_buffer[g_tx_tail]);
            g_tx_tail = (uint16_t)((g_tx_tail + 1U) % BSP_UART_TX_BUFFER_SIZE);
        } else {
            USART_ITConfig(USART1, USART_IT_TXE, DISABLE);
            g_tx_busy = 0U;
        }
    }

    if (USART_GetFlagStatus(USART1, USART_FLAG_ORE) != RESET) {
        (void)USART_ReceiveData(USART1);
    }
}
