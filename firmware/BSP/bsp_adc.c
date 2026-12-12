#include "bsp_adc.h"

#include "stm32f10x.h"

#define BSP_ADC_POT_CHANNEL ADC_Channel_11 /* PC1 / RA1 */

void bsp_adc_init(void) {
    GPIO_InitTypeDef gpio;
    ADC_InitTypeDef adc;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC | RCC_APB2Periph_ADC1, ENABLE);
    RCC_ADCCLKConfig(RCC_PCLK2_Div6);

    gpio.GPIO_Pin = GPIO_Pin_1;
    gpio.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(GPIOC, &gpio);

    ADC_DeInit(ADC1);
    adc.ADC_Mode = ADC_Mode_Independent;
    adc.ADC_ScanConvMode = DISABLE;
    adc.ADC_ContinuousConvMode = DISABLE;
    adc.ADC_ExternalTrigConv = ADC_ExternalTrigConv_None;
    adc.ADC_DataAlign = ADC_DataAlign_Right;
    adc.ADC_NbrOfChannel = 1;
    ADC_Init(ADC1, &adc);

    ADC_Cmd(ADC1, ENABLE);

    ADC_ResetCalibration(ADC1);
    while (ADC_GetResetCalibrationStatus(ADC1) != RESET) {
    }
    ADC_StartCalibration(ADC1);
    while (ADC_GetCalibrationStatus(ADC1) != RESET) {
    }
}

uint16_t bsp_adc_read_raw(uint8_t channel) {
    ADC_RegularChannelConfig(ADC1, channel, 1, ADC_SampleTime_55Cycles5);
    ADC_SoftwareStartConvCmd(ADC1, ENABLE);

    uint32_t timeout = 100000U;
    while (ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC) == RESET && timeout-- > 0U) {
    }
    if (timeout == 0U) {
        return 0U;
    }

    ADC_ClearFlag(ADC1, ADC_FLAG_EOC);
    return (uint16_t)ADC_GetConversionValue(ADC1);
}

uint8_t bsp_adc_read_heart_rate(void) {
    return bsp_adc_raw_to_heart_rate(bsp_adc_read_pot_raw());
}

uint16_t bsp_adc_read_pot_raw(void) {
    return bsp_adc_read_raw(BSP_ADC_POT_CHANNEL);
}

uint8_t bsp_adc_raw_to_heart_rate(uint16_t raw) {
    return (uint8_t)(60U + ((uint32_t)raw * 60U) / 4095U);
}
