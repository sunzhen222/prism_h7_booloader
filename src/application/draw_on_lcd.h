#ifndef _DRAW_ON_LCD_H
#define _DRAW_ON_LCD_H

#include "stdint.h"
#include "stdbool.h"
#include "lv_font.h"
#include "reduced_gl.h"


void PrintOnLcd(const lv_font_t *font, const char *format, ...);
int16_t DrawStringOnLcd(uint16_t x, uint16_t y, const char *string, ReducedGlColor_t color, const lv_font_t *font);
void DrawProgressBarOnLcd(uint16_t x, uint16_t y, uint16_t length, uint16_t width, uint8_t progress, ReducedGlColor_t color);

#endif
