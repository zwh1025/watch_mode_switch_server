#pragma once

#include <stdint.h>

#define BSP_LCD_WIDTH  240U
#define BSP_LCD_HEIGHT 320U

#define BSP_LCD_BLACK   0x0000U
#define BSP_LCD_WHITE   0xFFFFU
#define BSP_LCD_RED     0xF800U
#define BSP_LCD_GREEN   0x07E0U
#define BSP_LCD_BLUE    0x001FU
#define BSP_LCD_YELLOW  0xFFE0U
#define BSP_LCD_CYAN    0x07FFU
#define BSP_LCD_MAGENTA 0xF81FU
#define BSP_LCD_GRAY    0x8410U
#define BSP_LCD_DARK    0x18E3U

/*
 * The panel RS is wired to FSMC_A23. If a specific board revision maps RS
 * differently, change BSP_LCD_RS_OFFSET in bsp_lcd.c.
 */
void bsp_lcd_init(void);
void bsp_lcd_backlight(uint8_t on);

void bsp_lcd_clear(uint16_t color);
void bsp_lcd_fill_rect(uint16_t x, uint16_t y, uint16_t width, uint16_t height,
                       uint16_t color);
void bsp_lcd_draw_pixel(uint16_t x, uint16_t y, uint16_t color);
void bsp_lcd_draw_string(uint16_t x, uint16_t y, const char* text, uint16_t foreground,
                         uint16_t background, uint8_t scale);
