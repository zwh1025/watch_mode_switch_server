#include "bsp_lcd.h"

#include <stddef.h>

#include "bsp_delay.h"
#include "bsp_font5x7.h"
#include "stm32f10x.h"

#define BSP_LCD_BANK_ADDR   0x6C000000UL
#define BSP_LCD_RS_OFFSET   (1UL << 23)

#define LCD_CMD  (*(volatile uint16_t*)(BSP_LCD_BANK_ADDR))
#define LCD_DATA (*(volatile uint16_t*)(BSP_LCD_BANK_ADDR + BSP_LCD_RS_OFFSET))

static void lcd_write_cmd(uint8_t command) {
    LCD_CMD = command;
}

static void lcd_write_data8(uint8_t data) {
    LCD_DATA = data;
}

static void lcd_write_data16(uint16_t data) {
    LCD_DATA = data;
}

static void lcd_gpio_init(void) {
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOD |
                               RCC_APB2Periph_GPIOE | RCC_APB2Periph_GPIOG,
                           ENABLE);
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_FSMC, ENABLE);

    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;

    gpio.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_8 | GPIO_Pin_9 |
                    GPIO_Pin_10 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_Init(GPIOD, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_7 | GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10 |
                    GPIO_Pin_11 | GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 |
                    GPIO_Pin_15;
    GPIO_Init(GPIOE, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_4 | GPIO_Pin_5; /* NOE / NWE */
    GPIO_Init(GPIOD, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_12; /* NE4 */
    GPIO_Init(GPIOG, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_2; /* A23 / RS */
    GPIO_Init(GPIOE, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_1; /* backlight */
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init(GPIOA, &gpio);
    GPIO_ResetBits(GPIOA, GPIO_Pin_1);
}

static void lcd_fsmc_init(void) {
    FSMC_NORSRAMInitTypeDef fsmc;
    FSMC_NORSRAMTimingInitTypeDef timing;

    timing.FSMC_AddressSetupTime = 2;
    timing.FSMC_AddressHoldTime = 0;
    timing.FSMC_DataSetupTime = 10;
    timing.FSMC_BusTurnAroundDuration = 0;
    timing.FSMC_CLKDivision = 0;
    timing.FSMC_DataLatency = 0;
    timing.FSMC_AccessMode = FSMC_AccessMode_A;

    fsmc.FSMC_Bank = FSMC_Bank1_NORSRAM4;
    fsmc.FSMC_DataAddressMux = FSMC_DataAddressMux_Disable;
    fsmc.FSMC_MemoryType = FSMC_MemoryType_SRAM;
    fsmc.FSMC_MemoryDataWidth = FSMC_MemoryDataWidth_16b;
    fsmc.FSMC_BurstAccessMode = FSMC_BurstAccessMode_Disable;
    fsmc.FSMC_AsynchronousWait = FSMC_AsynchronousWait_Disable;
    fsmc.FSMC_WaitSignalPolarity = FSMC_WaitSignalPolarity_Low;
    fsmc.FSMC_WrapMode = FSMC_WrapMode_Disable;
    fsmc.FSMC_WaitSignalActive = FSMC_WaitSignalActive_BeforeWaitState;
    fsmc.FSMC_WriteOperation = FSMC_WriteOperation_Enable;
    fsmc.FSMC_WaitSignal = FSMC_WaitSignal_Disable;
    fsmc.FSMC_ExtendedMode = FSMC_ExtendedMode_Disable;
    fsmc.FSMC_WriteBurst = FSMC_WriteBurst_Disable;
    fsmc.FSMC_ReadWriteTimingStruct = &timing;
    fsmc.FSMC_WriteTimingStruct = &timing;

    FSMC_NORSRAMInit(&fsmc);
    FSMC_NORSRAMCmd(FSMC_Bank1_NORSRAM4, ENABLE);
}

static void lcd_cmd_data(uint8_t command, const uint8_t* data, uint8_t length) {
    lcd_write_cmd(command);
    for (uint8_t i = 0; i < length; ++i) {
        lcd_write_data8(data[i]);
    }
}

static void lcd_init_sequence(void) {
    static const uint8_t power_b[] = {0x00, 0x83, 0x30};
    static const uint8_t power_seq[] = {0x64, 0x03, 0x12, 0x81};
    static const uint8_t driver_timing[] = {0x85, 0x01, 0x79};
    static const uint8_t power_a[] = {0x39, 0x2C, 0x00, 0x34, 0x02};
    static const uint8_t pump_ratio[] = {0x20};
    static const uint8_t driver_timing_b[] = {0x00, 0x00};
    static const uint8_t power_1[] = {0x26};
    static const uint8_t power_2[] = {0x11};
    static const uint8_t vcom_1[] = {0x35, 0x3E};
    static const uint8_t vcom_2[] = {0xBE};
    static const uint8_t madctl[] = {0x48};
    static const uint8_t pixel_format[] = {0x55};
    static const uint8_t frame_rate[] = {0x00, 0x1B};
    static const uint8_t display_function[] = {0x0A, 0x82, 0x27};
    static const uint8_t enable_3g[] = {0x00};
    static const uint8_t gamma_disable[] = {0x01};
    static const uint8_t positive_gamma[] = {
        0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1,
        0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00};
    static const uint8_t negative_gamma[] = {
        0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1,
        0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F};

    lcd_cmd_data(0xCF, power_b, sizeof(power_b));
    lcd_cmd_data(0xED, power_seq, sizeof(power_seq));
    lcd_cmd_data(0xE8, driver_timing, sizeof(driver_timing));
    lcd_cmd_data(0xCB, power_a, sizeof(power_a));
    lcd_cmd_data(0xF7, pump_ratio, sizeof(pump_ratio));
    lcd_cmd_data(0xEA, driver_timing_b, sizeof(driver_timing_b));
    lcd_cmd_data(0xC0, power_1, sizeof(power_1));
    lcd_cmd_data(0xC1, power_2, sizeof(power_2));
    lcd_cmd_data(0xC5, vcom_1, sizeof(vcom_1));
    lcd_cmd_data(0xC7, vcom_2, sizeof(vcom_2));
    lcd_cmd_data(0x36, madctl, sizeof(madctl));
    lcd_cmd_data(0x3A, pixel_format, sizeof(pixel_format));
    lcd_cmd_data(0xB1, frame_rate, sizeof(frame_rate));
    lcd_cmd_data(0xB6, display_function, sizeof(display_function));
    lcd_cmd_data(0xF2, enable_3g, sizeof(enable_3g));
    lcd_cmd_data(0x26, gamma_disable, sizeof(gamma_disable));
    lcd_cmd_data(0xE0, positive_gamma, sizeof(positive_gamma));
    lcd_cmd_data(0xE1, negative_gamma, sizeof(negative_gamma));

    lcd_write_cmd(0x11);
    bsp_delay_ms(120);
    lcd_write_cmd(0x29);
    bsp_delay_ms(20);
}

static void lcd_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
    lcd_write_cmd(0x2A);
    lcd_write_data8((uint8_t)(x0 >> 8));
    lcd_write_data8((uint8_t)(x0 & 0xFFU));
    lcd_write_data8((uint8_t)(x1 >> 8));
    lcd_write_data8((uint8_t)(x1 & 0xFFU));

    lcd_write_cmd(0x2B);
    lcd_write_data8((uint8_t)(y0 >> 8));
    lcd_write_data8((uint8_t)(y0 & 0xFFU));
    lcd_write_data8((uint8_t)(y1 >> 8));
    lcd_write_data8((uint8_t)(y1 & 0xFFU));

    lcd_write_cmd(0x2C);
}

void bsp_lcd_init(void) {
    lcd_gpio_init();
    lcd_fsmc_init();
    bsp_lcd_backlight(0U);
    bsp_delay_ms(20U);

    lcd_write_cmd(0x01);
    bsp_delay_ms(120U);

    lcd_init_sequence();
    bsp_lcd_clear(BSP_LCD_BLACK);
    bsp_lcd_backlight(1U);
}

void bsp_lcd_backlight(uint8_t on) {
    if (on != 0U) {
        GPIO_SetBits(GPIOA, GPIO_Pin_1);
    } else {
        GPIO_ResetBits(GPIOA, GPIO_Pin_1);
    }
}

void bsp_lcd_clear(uint16_t color) {
    bsp_lcd_fill_rect(0U, 0U, BSP_LCD_WIDTH, BSP_LCD_HEIGHT, color);
}

void bsp_lcd_fill_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                       uint16_t color) {
    if (width == 0U || height == 0U || x >= BSP_LCD_WIDTH || y >= BSP_LCD_HEIGHT) {
        return;
    }
    if ((uint32_t)x + width > BSP_LCD_WIDTH) {
        width = (uint16_t)(BSP_LCD_WIDTH - x);
    }
    if ((uint32_t)y + height > BSP_LCD_HEIGHT) {
        height = (uint16_t)(BSP_LCD_HEIGHT - y);
    }

    lcd_set_window(x, y, (uint16_t)(x + width - 1U), (uint16_t)(y + height - 1U));
    const uint32_t count = (uint32_t)width * height;
    for (uint32_t i = 0U; i < count; ++i) {
        lcd_write_data16(color);
    }
}

void bsp_lcd_draw_pixel(uint16_t x, uint16_t y, uint16_t color) {
    if (x >= BSP_LCD_WIDTH || y >= BSP_LCD_HEIGHT) {
        return;
    }
    lcd_set_window(x, y, x, y);
    lcd_write_data16(color);
}

void bsp_lcd_draw_string(uint16_t x, uint16_t y, const char* text, uint16_t foreground,
                         uint16_t background, uint8_t scale) {
    if (text == NULL) {
        return;
    }
    if (scale == 0U) {
        scale = 1U;
    }

    const uint16_t glyph_width = (uint16_t)(6U * scale);
    const uint16_t glyph_height = (uint16_t)(8U * scale);
    if (x >= BSP_LCD_WIDTH || y >= BSP_LCD_HEIGHT) {
        return;
    }

    while (*text != '\0') {
        if ((uint32_t)x + glyph_width > BSP_LCD_WIDTH) {
            break;
        }
        if (y + glyph_height > BSP_LCD_HEIGHT) {
            break;
        }

        uint8_t character = (uint8_t)*text++;
        if (character < 32U || character > 126U) {
            character = (uint8_t)'?';
        }
        const uint8_t* glyph = bsp_font5x7[character];

        lcd_set_window(x, y, (uint16_t)(x + glyph_width - 1U),
                       (uint16_t)(y + glyph_height - 1U));
        for (uint8_t row = 0U; row < 8U; ++row) {
            for (uint8_t sy = 0U; sy < scale; ++sy) {
                for (uint8_t column = 0U; column < 6U; ++column) {
                    const uint8_t bits =
                        column < 5U ? glyph[column] : (uint8_t)0U;
                    const uint16_t color =
                        ((bits >> row) & 1U) != 0U ? foreground : background;
                    for (uint8_t sx = 0U; sx < scale; ++sx) {
                        lcd_write_data16(color);
                    }
                }
            }
        }
        x = (uint16_t)(x + glyph_width);
    }
}
