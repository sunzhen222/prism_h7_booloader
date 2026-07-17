/**************************************************************************************************
 * Copyright (c) keyst.one. 2020-2025. All rights reserved.
 * Description: Directly draw items on LCD with out GUI handler.
 * Author: leon sun
 * Create: 2023-4-8
 ************************************************************************************************/

#include "draw_on_lcd.h"
#include "stdio.h"
#include "string.h"
#include "lv_font.h"
//#include "lv_color.h"
#include "drv_lcd.h"
#include "assert.h"
#include "user_delay.h"
#include "math.h"
#include "stdlib.h"
#include "stdarg.h"


#define TEXT_LINE_GAP               3
#define DRAW_MAX_STRING_LEN         256

#if REDUCED_GL_PIXEL_FORMAT == REDUCED_GL_PIXEL_FORMAT_RGB565
typedef uint16_t ReducedGlPixel_t;

#define REDUCED_GL_COLOR_RED_MAX     31U
#define REDUCED_GL_COLOR_GREEN_MAX   63U
#define REDUCED_GL_COLOR_BLUE_MAX    31U
#elif REDUCED_GL_PIXEL_FORMAT == REDUCED_GL_PIXEL_FORMAT_RGB666
typedef struct __attribute__((packed))
{
    uint8_t red;
    uint8_t green;
    uint8_t blue;
}
ReducedGlPixel_t;

#define REDUCED_GL_COLOR_RED_MAX     63U
#define REDUCED_GL_COLOR_GREEN_MAX   63U
#define REDUCED_GL_COLOR_BLUE_MAX    63U
#endif

static uint8_t ReducedGlGetRed(ReducedGlColor_t color);
static uint8_t ReducedGlGetGreen(ReducedGlColor_t color);
static uint8_t ReducedGlGetBlue(ReducedGlColor_t color);
static ReducedGlPixel_t ReducedGlPixelFromColor(ReducedGlColor_t color);
static ReducedGlPixel_t ReducedGlPixelFromChannels(uint8_t red, uint8_t green, uint8_t blue);
static void DrawLetterOnLcd(uint16_t x, uint16_t y, uint16_t width, uint16_t height, lv_font_glyph_dsc_t *dsc, const uint8_t *map_p, ReducedGlColor_t color);


static ReducedGlColor_t g_bgColor = 0;

static uint8_t ReducedGlGetRed(ReducedGlColor_t color)
{
#if REDUCED_GL_PIXEL_FORMAT == REDUCED_GL_PIXEL_FORMAT_RGB565
    return (uint8_t)((color >> 11) & 0x1FU);
#else
    return (uint8_t)(((color >> 16) & 0xFFU) >> 2);
#endif
}

static uint8_t ReducedGlGetGreen(ReducedGlColor_t color)
{
#if REDUCED_GL_PIXEL_FORMAT == REDUCED_GL_PIXEL_FORMAT_RGB565
    return (uint8_t)((color >> 5) & 0x3FU);
#else
    return (uint8_t)(((color >> 8) & 0xFFU) >> 2);
#endif
}

static uint8_t ReducedGlGetBlue(ReducedGlColor_t color)
{
#if REDUCED_GL_PIXEL_FORMAT == REDUCED_GL_PIXEL_FORMAT_RGB565
    return (uint8_t)(color & 0x1FU);
#else
    return (uint8_t)((color & 0xFFU) >> 2);
#endif
}

static ReducedGlPixel_t ReducedGlPixelFromColor(ReducedGlColor_t color)
{
#if REDUCED_GL_PIXEL_FORMAT == REDUCED_GL_PIXEL_FORMAT_RGB565
    return (uint16_t)color;
#else
    ReducedGlPixel_t pixel;

    pixel.red = (uint8_t)(color >> 16);
    pixel.green = (uint8_t)(color >> 8);
    pixel.blue = (uint8_t)color;
    return pixel;
#endif
}

static ReducedGlPixel_t ReducedGlPixelFromChannels(uint8_t red, uint8_t green, uint8_t blue)
{
#if REDUCED_GL_PIXEL_FORMAT == REDUCED_GL_PIXEL_FORMAT_RGB565
    return (ReducedGlPixel_t)((((uint16_t)red & 0x1FU) << 11) | (((uint16_t)green & 0x3FU) << 5) | ((uint16_t)blue & 0x1FU));
#else
    ReducedGlPixel_t pixel;

    pixel.red = (uint8_t)((red & 0x3FU) << 2);
    pixel.green = (uint8_t)((green & 0x3FU) << 2);
    pixel.blue = (uint8_t)((blue & 0x3FU) << 2);
    return pixel;
#endif
}

void PrintOnLcd(const lv_font_t *font, const char *format, ...)
{
    static uint16_t yCursor = 10;
    char str[DRAW_MAX_STRING_LEN];
    va_list argList;
    va_start(argList, format);
    vsprintf(str, format, argList);
    printf(str);
    yCursor = DrawStringOnLcd(10, yCursor, str, _COLOR_MAKE(255, 255, 255), font);
    va_end(argList);
}


/// @brief Draw string on lcd.
/// @param[in] x Coordinate x.
/// @param[in] y Coordinate y.
/// @param[in] string
/// @param[in] color
/// @param[in] font
int16_t DrawStringOnLcd(uint16_t x, uint16_t y, const char *string, ReducedGlColor_t color, const lv_font_t *font)
{
    const uint8_t *bitmap;
    uint16_t charWidth, charHeight, xCursor;
    uint32_t len = strlen(string);
    lv_font_glyph_dsc_t dsc;

    charHeight = lv_font_get_line_height(font);
    xCursor = x;
    for (uint32_t i = 0; i < len; i++) {
        if (string[i] == '\r') {
            continue;
        }
        if (string[i] == '\n') {
            //new line.
            xCursor = x;
            y += (charHeight + TEXT_LINE_GAP);
            continue;
        }
        charWidth = lv_font_get_glyph_width(font, string[i], string[i + 1]);
        bitmap = lv_font_get_glyph_bitmap(font, string[i]);
        lv_font_get_glyph_dsc(font, &dsc, string[i], string[i + 1]);
        //printf("%c:\r\n", string[i]);
        //printf("charWidth=%d,adv_w=%d,box_h=%d,box_w=%d,bpp=%d,is_placeholder=%d,ofs_x=%d,ofs_y=%d\r\n", charWidth, dsc.adv_w, dsc.box_h, dsc.box_w, dsc.bpp, dsc.is_placeholder, dsc.ofs_x, dsc.ofs_y);
        if (xCursor + charWidth >= LCD_DISPLAY_WIDTH - 1) {
            //new line
            xCursor = x;
            y += (charHeight + TEXT_LINE_GAP);
        }
        DrawLetterOnLcd(xCursor, y, charWidth, charHeight, &dsc, bitmap, color);
        xCursor += charWidth;
    }
    return y + charHeight + TEXT_LINE_GAP;
}


/// @brief Draw progress bar on lcd.
/// @param[in] x Coordinate x.
/// @param[in] y Coordinate y.
/// @param[in] progress 0-100.
/// @param[in] color
void DrawProgressBarOnLcd(uint16_t x, uint16_t y, uint16_t length, uint16_t width, uint8_t progress, ReducedGlColor_t color)
{
    ReducedGlPixel_t pixelMap[length * width];
    ReducedGlPixel_t fgPixel = ReducedGlPixelFromColor(color);
    ReducedGlPixel_t darkPixel = ReducedGlPixelFromColor(_COLOR_MAKE(50, 50, 50));
    ReducedGlPixel_t bgPixel = ReducedGlPixelFromColor(g_bgColor);
    uint16_t row, col;
    int32_t pow1, pow2, radius, radiusPow, centerX;
    bool progressPositive, outOfArc;

    radius = width / 2;
    radiusPow = radius * radius;
    for (col = 0; col < length; col++) {
        progressPositive = (col < length * progress / 100);
        for (row = 0; row < width; row++) {
            outOfArc = false;
            if (col < radius || col > length - radius) {
                //arc calc
                centerX = col < radius ? radius : length - radius;
                pow1 = abs(centerX - col);
                pow1 = pow1 * pow1;
                pow2 = abs((int32_t)radius - row);
                pow2 = pow2 * pow2;
                //printf("radius=%d,col=%d,row=%d,pow1=%d,pow2=%d,radiusPow=%d\r\n", radius, col, row, pow1, pow2, radiusPow);
                if (pow1 + pow2 > radiusPow) {
                    outOfArc = true;
                }
            }
            if (outOfArc) {
                pixelMap[row * length + col] = bgPixel;
            } else if (progressPositive) {
                pixelMap[row * length + col] = fgPixel;
            } else {
                pixelMap[row * length + col] = darkPixel;
            }
        }
    }
    LcdDraw(x, y, x + length - 1, y + width - 1, pixelMap);
}


static void DrawLetterOnLcd(uint16_t x, uint16_t y, uint16_t width, uint16_t height, lv_font_glyph_dsc_t *dsc, const uint8_t *map_p, ReducedGlColor_t color)
{
    uint16_t row, col, i, gapX, gapY, gapW, gapH, j;
    uint8_t pixel, r, b, g;
    uint32_t maxHeight = height > (height - dsc->box_h - dsc->ofs_y) ? height : (height - dsc->box_h - dsc->ofs_y);
    ReducedGlPixel_t pixelMap[width * maxHeight];
    ReducedGlPixel_t pixelColor;
    ReducedGlPixel_t bgPixel = ReducedGlPixelFromColor(g_bgColor);

    r = ReducedGlGetRed(color);
    g = ReducedGlGetGreen(color);
    b = ReducedGlGetBlue(color);

    if (height > dsc->box_h && dsc->box_w > 0 && dsc->box_h > 0) {
        for (j = 0; j < (height - dsc->box_h - dsc->ofs_y) * width; j++) {
            pixelMap[j] = bgPixel;
        }
        //memset(pixelMap, 0x00, (height - dsc->box_h - dsc->ofs_y) * width * 2);
        LcdDraw(x, y, x + width - 1, y + (height - dsc->box_h - dsc->ofs_y) - 1, pixelMap);
    }
    i = 0;
    for (row = 0; row < dsc->box_h; row++) {
        for (col = 0; col < dsc->box_w; col++) {
            pixel = (map_p[i / 2] >> ((i % 2) == 0 ? 4 : 0)) & 0x0F;
            if (pixel == 0) {
                pixelMap[i] = bgPixel;
            } else {
                pixelColor = ReducedGlPixelFromChannels((uint8_t)((r * pixel / 15) & REDUCED_GL_COLOR_RED_MAX),
                                                        (uint8_t)((g * pixel / 15) & REDUCED_GL_COLOR_GREEN_MAX),
                                                        (uint8_t)((b * pixel / 15) & REDUCED_GL_COLOR_BLUE_MAX));
                pixelMap[i] = pixelColor;
            }
            i++;
        }
    }
    if (dsc->box_w > 0 && dsc->box_h > 0) {
        LcdDraw(x, y + height - dsc->box_h - dsc->ofs_y, x + dsc->box_w - 1, y + height - dsc->ofs_y - 1, pixelMap);
        //printf("x=%d,y=%d,box_w=%d,box_h=%d,width=%d\r\n", x, y, dsc->box_w, dsc->box_h, width);
    }
    if (width > dsc->box_w) {
        gapX = x + dsc->box_w;
        gapY = y;
        gapW = width - dsc->box_w;
        gapH = height;
        for (j = 0; j < gapW * gapH; j++) {
            pixelMap[j] = bgPixel;
        }
        //memset(pixelMap, 0x00, gapW * gapH * 2);
        LcdDraw(gapX, gapY, gapX + gapW - 1, gapY + gapH - 1, pixelMap);
        //printf("width=%d,box_w=%d,gapX=%d,gapY=%d,gapW=%d,gapH=%d\r\n", width, dsc->box_w, gapX, gapY, gapW, gapH);
    }
}

