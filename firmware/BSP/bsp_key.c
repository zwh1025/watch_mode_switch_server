#include "bsp_key.h"

#include "stm32f10x.h"

void bsp_key_init(void) {
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC, ENABLE);

    gpio.GPIO_Pin = GPIO_Pin_0;
    gpio.GPIO_Mode = GPIO_Mode_IPD;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOA, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_13;
    gpio.GPIO_Mode = GPIO_Mode_IPD;
    GPIO_Init(GPIOC, &gpio);
}

uint8_t bsp_key_read_raw(void) {
    uint8_t keys = 0U;
    if (GPIO_ReadInputDataBit(GPIOA, GPIO_Pin_0) == Bit_SET) {
        keys |= BSP_KEY_KEY1;
    }
    if (GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_13) == Bit_SET) {
        keys |= BSP_KEY_KEY2;
    }
    return keys;
}
