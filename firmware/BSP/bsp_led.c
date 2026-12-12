#include "bsp_led.h"

#include "stm32f10x.h"

#define LED_R_PIN GPIO_Pin_5
#define LED_G_PIN GPIO_Pin_0
#define LED_B_PIN GPIO_Pin_1
#define LED_ALL_PINS (LED_R_PIN | LED_G_PIN | LED_B_PIN)

void bsp_led_init(void) {
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    gpio.GPIO_Pin = LED_ALL_PINS;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOB, &gpio);

    /* Active low: set all off. */
    GPIO_SetBits(GPIOB, LED_ALL_PINS);
}

void bsp_led_set(uint8_t mask) {
    uint16_t output = (uint16_t)GPIO_ReadOutputData(GPIOB);
    output |= LED_ALL_PINS;

    if ((mask & BSP_LED_RED) != 0U) {
        output &= (uint16_t)~LED_R_PIN;
    }
    if ((mask & BSP_LED_GREEN) != 0U) {
        output &= (uint16_t)~LED_G_PIN;
    }
    if ((mask & BSP_LED_BLUE) != 0U) {
        output &= (uint16_t)~LED_B_PIN;
    }

    GPIO_Write(GPIOB, output);
}

void bsp_led_off(void) {
    GPIO_SetBits(GPIOB, LED_ALL_PINS);
}
