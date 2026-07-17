/**************************************************************************************************
 * Copyright (c) Keystone. 2020-2025. All rights reserved.
 * Description: Reduced graphic lib, supporting button and label.
 * Author: leon sun
 * Create: 2023-7-24
 ************************************************************************************************/

#ifndef _REDUCED_GL_H
#define _REDUCED_GL_H

#include "stdint.h"
#include "stdbool.h"

#define REDUCED_GL_PIXEL_FORMAT_RGB565   2U
#define REDUCED_GL_PIXEL_FORMAT_RGB666   3U

#ifndef REDUCED_GL_PIXEL_FORMAT
#define REDUCED_GL_PIXEL_FORMAT          REDUCED_GL_PIXEL_FORMAT_RGB666
#endif

typedef uint32_t ReducedGlColor_t;


typedef void (*DispCallbackFunc_t)(void);

typedef enum {
    WIDGET_TYPE_UNKNOWN = 0,
    WIDGET_TYPE_BUTTON,
    WIDGET_TYPE_LABEL,
} WidgetType;


typedef struct __WidgetNode_t {
    WidgetType type;
    uint16_t x;
    uint16_t y;
    bool refresh;
    void *widget;
    struct __WidgetNode_t *next;
} WidgetNode_t;


typedef struct {
    uint16_t w;
    uint16_t h;
    ReducedGlColor_t color;
    ReducedGlColor_t pressedColor;
    bool pressed;
    char *text;
    DispCallbackFunc_t callbackFunc;
} WidgetButton_t;


typedef struct {
    ReducedGlColor_t color;
    char *text;
} WidgetLabel_t;

#if REDUCED_GL_PIXEL_FORMAT == REDUCED_GL_PIXEL_FORMAT_RGB565
#define __COLOR_MAKE(r8, g8, b8) (((uint16_t)(((r8) >> 3) & 0x1FU) << 11) | ((uint16_t)(((g8) >> 2) & 0x3FU) << 5) | (uint16_t)(((b8) >> 3) & 0x1FU))
#elif REDUCED_GL_PIXEL_FORMAT == REDUCED_GL_PIXEL_FORMAT_RGB666
#define __COLOR_MAKE(r8, g8, b8) (((uint32_t)((r8) & 0xFCU) << 16) | ((uint32_t)((g8) & 0xFCU) << 8) | (uint32_t)((b8) & 0xFCU))
#else
#error "Unsupported REDUCED_GL_PIXEL_FORMAT"
#endif

ReducedGlColor_t _COLOR_MAKE(uint8_t r8, uint8_t g8, uint8_t b8);
void ReducedGlInit(void);
void DeleteAllWidgets(void);
WidgetButton_t *CreateButton(uint16_t x, uint16_t y, uint16_t w, uint16_t h, ReducedGlColor_t color, ReducedGlColor_t pressedColor, const char *text, DispCallbackFunc_t func);
WidgetLabel_t *CreateLabel(uint16_t x, uint16_t y, ReducedGlColor_t color, const char *text);
void SetLabelText(WidgetLabel_t *pWidgetLabel, const char *text);
void ReducedGlHandler(void);





#endif
