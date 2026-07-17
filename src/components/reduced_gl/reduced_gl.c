#include "reduced_gl.h"
#include "stdio.h"
#include "string.h"
#include "user_delay.h"
#include "user_utils.h"
#include "drv_lcd.h"
#include "drv_touch.h"
#include "user_memory.h"
#include "draw_on_lcd.h"


LV_FONT_DECLARE(lv_font_montserrat_14)

#define TEXT_LINE_GAP               3


static void TouchPadCallback(void);
static DispCallbackFunc_t TouchHandle(uint16_t x, uint16_t y, bool pressed);
static void AddWidget(uint16_t x, uint16_t y, WidgetType type, void *widget);
//static void SetWidgetRefresh(void *widget);
static void SetAllWidgetsRefresh(void);
static void DrawWidgets(void);
static void DrawButton(WidgetButton_t *pButton, uint16_t x, uint16_t y);
static void DrawLabel(WidgetLabel_t *pLabel, uint16_t x, uint16_t y);
static void DrawRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, ReducedGlColor_t color);
static void DrawText(uint16_t x, uint16_t y, const char *text, ReducedGlColor_t color, ReducedGlColor_t bgColor, const lv_font_t *font);
static uint16_t GetTextWidth(const char *text, const lv_font_t *font);
static void DrawLetter(uint16_t x, uint16_t y, uint16_t width, uint16_t height, lv_font_glyph_dsc_t *dsc, const uint8_t *map_p, ReducedGlColor_t color, ReducedGlColor_t bgColor);

static TouchStatus_t g_touchStatus;

WidgetNode_t *widgetHead = NULL;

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


ReducedGlColor_t _COLOR_MAKE(uint8_t r8, uint8_t g8, uint8_t b8)
{
    ReducedGlColor_t colorTemp = __COLOR_MAKE(r8, g8, b8);
    //return (colorTemp >> 8) | (colorTemp << 8);
    return colorTemp;
}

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

void ReducedGlInit(void)
{
    TouchInit(TouchPadCallback);
}

static void TouchPadCallback(void)
{
    TouchGetStatus(&g_touchStatus);
}

static void AddWidget(uint16_t x, uint16_t y, WidgetType type, void *widget)
{
    WidgetNode_t *node = widgetHead;
    WidgetNode_t *newNode;
    while (node != NULL) {
        if (node->next == NULL) {
            break;
        }
        node = node->next;
    }
    newNode = SRAM_MALLOC(sizeof(WidgetNode_t));
    memset(newNode, 0, sizeof(WidgetNode_t));
    if (widgetHead == NULL) {
        widgetHead = newNode;
    } else {
        node->next = newNode;
    }
    newNode->x = x;
    newNode->y = y;
    newNode->type = type;
    newNode->widget = widget;
    newNode->refresh = true;
}

static void SetAllWidgetsRefresh(void)
{
    WidgetNode_t *node = widgetHead;

    while (node != NULL) {
        node->refresh = true;
        node = node->next;
    }
}

void DeleteAllWidgets(void)
{
    WidgetNode_t *node = widgetHead;
    WidgetNode_t *nextNode;
    while (node != NULL) {
        nextNode = node->next;
        if (node->type == WIDGET_TYPE_BUTTON) {
            SRAM_FREE(((WidgetButton_t *)(node->widget))->text);
        } else if (node->type == WIDGET_TYPE_LABEL) {
            SRAM_FREE(((WidgetLabel_t *)(node->widget))->text);
        }
        SRAM_FREE(node->widget);
        SRAM_FREE(node);
        node = nextNode;
    }
    widgetHead = NULL;
    LcdClear(0);
}

WidgetButton_t *CreateButton(uint16_t x, uint16_t y, uint16_t w, uint16_t h, ReducedGlColor_t color, ReducedGlColor_t pressedColor, const char *text, DispCallbackFunc_t func)
{
    WidgetButton_t *pWidgetButton = SRAM_MALLOC(sizeof(WidgetButton_t));
    memset(pWidgetButton, 0, sizeof(WidgetButton_t));
    pWidgetButton->w = w;
    pWidgetButton->h = h;
    pWidgetButton->color = color;
    pWidgetButton->pressedColor = pressedColor;
    pWidgetButton->callbackFunc = func;
    pWidgetButton->text = SRAM_MALLOC(strlen(text) + 1);
    strcpy(pWidgetButton->text, text);
    AddWidget(x, y, WIDGET_TYPE_BUTTON, pWidgetButton);
    return pWidgetButton;
}

WidgetLabel_t *CreateLabel(uint16_t x, uint16_t y, ReducedGlColor_t color, const char *text)
{
    WidgetLabel_t *pWidgetLabel = SRAM_MALLOC(sizeof(WidgetLabel_t));
    memset(pWidgetLabel, 0, sizeof(WidgetLabel_t));
    pWidgetLabel->color = color;
    pWidgetLabel->text = SRAM_MALLOC(strlen(text) + 1);
    strcpy(pWidgetLabel->text, text);
    AddWidget(x, y, WIDGET_TYPE_LABEL, pWidgetLabel);
    return pWidgetLabel;
}

void SetLabelText(WidgetLabel_t *pWidgetLabel, const char *text)
{
    SRAM_FREE(pWidgetLabel->text);
    pWidgetLabel->text = SRAM_MALLOC(strlen(text) + 1);
    strcpy(pWidgetLabel->text, text);
    SetAllWidgetsRefresh();
    ReducedGlHandler();
}

void ReducedGlHandler(void)
{
    TouchStatus_t point;
    DispCallbackFunc_t func = NULL;
    static TouchStatus_t lastPoint = {0};

    TouchProcess();
    memcpy(&point, &g_touchStatus, sizeof(TouchStatus_t));
    if (memcmp(&lastPoint, &point, 5) != 0) {
        //printf("x=%d,y=%d,pressed=%d\r\n", point.x, point.y, point.touch);
        memcpy(&lastPoint, &point, sizeof(TouchStatus_t));
        func = TouchHandle(point.x, point.y, point.touch != 0);
    }
    DrawWidgets();
    if (func != NULL) {
        func();
    }
    UserDelay(20);
}

static DispCallbackFunc_t TouchHandle(uint16_t x, uint16_t y, bool pressed)
{
    static uint16_t lastX = 0;
    static uint16_t lastY = 0;
    static bool lastPressed = false;
    static uint16_t pressedX = 0;
    static uint16_t pressedY = 0;
    WidgetNode_t *node = widgetHead;
    WidgetButton_t *pButton;
    DispCallbackFunc_t func = NULL;

    if (lastPressed == false && pressed == true) {
        //press
        pressedX = x;
        pressedY = y;
        while (node != NULL) {
            if (node->type == WIDGET_TYPE_BUTTON) {
                pButton = node->widget;
                if (x >= node->x && x <= (node->x + pButton->w) && y >= node->y && y <= (node->y + pButton->h)) {
                    pButton->pressed = true;
                    node->refresh = true;
                }
            }
            node = node->next;
        }
    } else if (lastPressed == true && pressed == false) {
        //release
        while (node != NULL) {
            if (node->type == WIDGET_TYPE_BUTTON) {
                pButton = node->widget;
                if (lastX >= node->x && lastX <= (node->x + pButton->w) && lastY >= node->y && lastY <= (node->y + pButton->h)) {
                    if (pressedX >= node->x && pressedX <= (node->x + pButton->w) && pressedY >= node->y && pressedY <= (node->y + pButton->h)) {
                        if (pButton->callbackFunc != NULL) {
                            func = pButton->callbackFunc;
                        }
                    }
                }
                pButton->pressed = false;
                node->refresh = true;
            }
            node = node->next;
        }
    }
    lastX = x;
    lastY = y;
    lastPressed = pressed;
    return func;
}

static void DrawWidgets(void)
{
    uint32_t nodeCount = 0;
    WidgetNode_t *node = widgetHead;
    while (node != NULL) {
        if (node->refresh) {
            nodeCount++;
            node->refresh = false;
            if (node->type == WIDGET_TYPE_BUTTON) {
                DrawButton((WidgetButton_t *)node->widget, node->x, node->y);
            } else if (node->type == WIDGET_TYPE_LABEL) {
                DrawLabel((WidgetLabel_t *)node->widget, node->x, node->y);
            }
        }
        node = node->next;
    }
}

static void DrawButton(WidgetButton_t *pButton, uint16_t x, uint16_t y)
{
    ReducedGlColor_t color = _COLOR_MAKE(255, 255, 255);
    uint16_t textX, textY, textPixelLen;

    textPixelLen = GetTextWidth(pButton->text, &lv_font_montserrat_14);
    textX = pButton->w > textPixelLen ? x + (pButton->w - textPixelLen) / 2 : x;
    textY = pButton->h > lv_font_get_line_height(&lv_font_montserrat_14) ? y + (pButton->h - lv_font_get_line_height(&lv_font_montserrat_14)) / 2 : y;
    if (pButton->pressed) {
        DrawRect(x, y, pButton->w, pButton->h, pButton->pressedColor);
        DrawText(textX, textY, pButton->text, color, pButton->pressedColor, &lv_font_montserrat_14);
    } else {
        DrawRect(x, y, pButton->w, pButton->h, pButton->color);
        DrawText(textX, textY, pButton->text, color, pButton->color, &lv_font_montserrat_14);
    }
}

static void DrawLabel(WidgetLabel_t *pLabel, uint16_t x, uint16_t y)
{
    DrawText(x, y, pLabel->text, pLabel->color, 0, &lv_font_montserrat_14);
}

static void DrawRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, ReducedGlColor_t color)
{
    ReducedGlPixel_t *colors;
    ReducedGlPixel_t pixelColor = ReducedGlPixelFromColor(color);

    colors = SRAM_MALLOC((uint32_t)w * h * sizeof(ReducedGlPixel_t));
    for (uint32_t i = 0; i < w * h; i++) {
        colors[i] = pixelColor;
    }
    LcdDraw(x, y, x + w - 1, y + h - 1, colors);
    SRAM_FREE(colors);
}

static uint16_t GetTextWidth(const char *text, const lv_font_t *font)
{
    uint16_t width = 0;
    uint32_t len;

    len = strlen(text);
    for (uint32_t i = 0; i < len; i++) {
        width += lv_font_get_glyph_width(font, text[i], text[i + 1]);
    }
    return width;
}

static void DrawText(uint16_t x, uint16_t y, const char *text, ReducedGlColor_t color, ReducedGlColor_t bgColor, const lv_font_t *font)
{
    const uint8_t *bitmap;
    uint16_t charWidth, charHeight, xCursor;
    uint32_t len = strlen(text);
    lv_font_glyph_dsc_t dsc;

    charHeight = lv_font_get_line_height(font);
    xCursor = x;
    for (uint32_t i = 0; i < len; i++) {
        charWidth = lv_font_get_glyph_width(font, text[i], text[i + 1]);
        bitmap = lv_font_get_glyph_bitmap(font, text[i]);
        lv_font_get_glyph_dsc(font, &dsc, text[i], text[i + 1]);
        DrawLetter(xCursor, y, charWidth, charHeight, &dsc, bitmap, color, bgColor);
        xCursor += charWidth;
    }
}

static void DrawLetter(uint16_t x, uint16_t y, uint16_t width, uint16_t height, lv_font_glyph_dsc_t *dsc, const uint8_t *map_p, ReducedGlColor_t color, ReducedGlColor_t bgColor)
{
    uint16_t row, col, i, gapX, gapY, gapW, gapH, j;
    uint8_t pixel, r, b, g;
    uint32_t maxHeight = height > (height - dsc->box_h - dsc->ofs_y) ? height : (height - dsc->box_h - dsc->ofs_y);
    ReducedGlPixel_t pixelMap[width * maxHeight];
    ReducedGlPixel_t pixelColor;
    ReducedGlPixel_t bgPixel;

    bgPixel = ReducedGlPixelFromColor(bgColor);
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
