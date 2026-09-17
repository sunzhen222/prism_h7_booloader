#include "drv_lcd.h"

#include "drv_fmc.h"
#include "stm32h7xx_hal.h"

#define LCD_FMC_BASE_ADDRESS 0x60000000UL
#define LCD_FMC_DATA_ADDRESS (LCD_FMC_BASE_ADDRESS + (1UL << 17))
#define LCD_COMMAND_REG (*(volatile uint16_t *)LCD_FMC_BASE_ADDRESS)
#define LCD_DATA_REG    (*(volatile uint16_t *)LCD_FMC_DATA_ADDRESS)

#define LCD_POWER_GPIO GPIOA
#define LCD_POWER_PIN GPIO_PIN_5
#define LCD_BACKLIGHT_GPIO GPIOA
#define LCD_BACKLIGHT_PIN GPIO_PIN_0
#define LCD_RESET_GPIO GPIOE
#define LCD_RESET_PIN GPIO_PIN_15

static bool g_lcdOpen;

static void LcdWriteCommand(uint8_t command);
static void LcdWriteParameter(uint8_t parameter);
static void LcdSetAddress(uint16_t startX, uint16_t startY, uint16_t endX,
                          uint16_t endY);
static void LcdConfig(void);

void LcdInit(void)
{
    GPIO_InitTypeDef gpio = {0};

    FmcInit();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();

    HAL_GPIO_WritePin(LCD_POWER_GPIO, LCD_POWER_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LCD_BACKLIGHT_GPIO, LCD_BACKLIGHT_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LCD_RESET_GPIO, LCD_RESET_PIN, GPIO_PIN_RESET);

    gpio.Pin = LCD_POWER_PIN | LCD_BACKLIGHT_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOA, &gpio);

    gpio.Pin = LCD_RESET_PIN;
    HAL_GPIO_Init(GPIOE, &gpio);

    LcdOpen();
    LcdClear(0U);
    SetLcdBackLight(100U);
}

void LcdOpen(void)
{
    if (g_lcdOpen) {
        return;
    }

    HAL_GPIO_WritePin(LCD_POWER_GPIO, LCD_POWER_PIN, GPIO_PIN_SET);
    LcdReset();
    LcdConfig();
    g_lcdOpen = true;
}

void LcdClose(void)
{
    SetLcdBackLight(0U);
    HAL_GPIO_WritePin(LCD_RESET_GPIO, LCD_RESET_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(LCD_POWER_GPIO, LCD_POWER_PIN, GPIO_PIN_RESET);
    g_lcdOpen = false;
}

bool LcdIsOpen(void)
{
    return g_lcdOpen;
}

void SetLcdBackLight(uint32_t brightness)
{
    HAL_GPIO_WritePin(LCD_BACKLIGHT_GPIO, LCD_BACKLIGHT_PIN,
                      brightness == 0U ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

void LcdReset(void)
{
    HAL_GPIO_WritePin(LCD_RESET_GPIO, LCD_RESET_PIN, GPIO_PIN_RESET);
    HAL_Delay(100U);
    HAL_GPIO_WritePin(LCD_RESET_GPIO, LCD_RESET_PIN, GPIO_PIN_SET);
    HAL_Delay(200U);
}

void LcdDraw(uint16_t startX, uint16_t startY, uint16_t endX, uint16_t endY,
             const void *map)
{
    const uint16_t *pixels = map;
    uint32_t count;

    if (!g_lcdOpen || (pixels == NULL) || (startX > endX) ||
            (startY > endY) || (endX >= LCD_DISPLAY_WIDTH) ||
            (endY >= LCD_DISPLAY_HEIGHT)) {
        return;
    }

    count = ((uint32_t)endX - startX + 1U) *
            ((uint32_t)endY - startY + 1U);
    LcdSetAddress(startX, startY, endX, endY);
    while (count-- != 0U) {
        LCD_DATA_REG = *pixels++;
    }
}

bool LcdDrawDma(uint16_t startX, uint16_t startY, uint16_t endX,
                uint16_t endY, const void *map,
                LcdDrawCompleteCallback_t completeCallback, void *argument)
{
    LcdDraw(startX, startY, endX, endY, map);
    if (completeCallback != NULL) {
        completeCallback(argument);
    }
    return true;
}

void LcdDmaIrqHandler(void)
{
}

void LcdClear(uint16_t color)
{
    uint32_t count = LCD_DISPLAY_WIDTH * LCD_DISPLAY_HEIGHT;

    if (!g_lcdOpen) {
        return;
    }
    LcdSetAddress(0U, 0U, LCD_DISPLAY_WIDTH - 1U,
                  LCD_DISPLAY_HEIGHT - 1U);
    while (count-- != 0U) {
        LCD_DATA_REG = color;
    }
}

void LcdClearArea(uint16_t startX, uint16_t startY, uint16_t endX,
                  uint16_t endY, uint16_t color)
{
    uint32_t count;

    if (!g_lcdOpen || (startX > endX) || (startY > endY) ||
            (endX >= LCD_DISPLAY_WIDTH) || (endY >= LCD_DISPLAY_HEIGHT)) {
        return;
    }
    count = ((uint32_t)endX - startX + 1U) *
            ((uint32_t)endY - startY + 1U);
    LcdSetAddress(startX, startY, endX, endY);
    while (count-- != 0U) {
        LCD_DATA_REG = color;
    }
}

static void LcdWriteCommand(uint8_t command)
{
    LCD_COMMAND_REG = command;
}

static void LcdWriteParameter(uint8_t parameter)
{
    LCD_DATA_REG = parameter;
}

static void LcdSetAddress(uint16_t startX, uint16_t startY, uint16_t endX,
                          uint16_t endY)
{
    LcdWriteCommand(0x2AU);
    LcdWriteParameter((uint8_t)(startX >> 8U));
    LcdWriteParameter((uint8_t)startX);
    LcdWriteParameter((uint8_t)(endX >> 8U));
    LcdWriteParameter((uint8_t)endX);
    LcdWriteCommand(0x2BU);
    LcdWriteParameter((uint8_t)(startY >> 8U));
    LcdWriteParameter((uint8_t)startY);
    LcdWriteParameter((uint8_t)(endY >> 8U));
    LcdWriteParameter((uint8_t)endY);
    LcdWriteCommand(0x2CU);
}

static void LcdConfig(void)
{
    static const uint8_t gammaPositive[] = {
        0x00U, 0x08U, 0x0CU, 0x02U, 0x0EU, 0x04U, 0x30U, 0x45U,
        0x47U, 0x04U, 0x0CU, 0x0AU, 0x2EU, 0x34U, 0x0FU
    };
    static const uint8_t gammaNegative[] = {
        0x00U, 0x11U, 0x0DU, 0x01U, 0x0FU, 0x05U, 0x39U, 0x36U,
        0x51U, 0x06U, 0x0FU, 0x0DU, 0x33U, 0x37U, 0x0FU
    };

    HAL_Delay(120U);
    LcdWriteCommand(0xF7U);
    LcdWriteParameter(0xA9U);
    LcdWriteParameter(0x51U);
    LcdWriteParameter(0x2CU);
    LcdWriteParameter(0x82U);
    LcdWriteCommand(0x36U);
    LcdWriteParameter(0x48U);
    LcdWriteCommand(0xB4U);
    LcdWriteParameter(0x02U);
    LcdWriteCommand(0xB1U);
    LcdWriteParameter(0xA0U);
    LcdWriteParameter(0x11U);
    LcdWriteCommand(0xC0U);
    LcdWriteParameter(0x0FU);
    LcdWriteParameter(0x0FU);
    LcdWriteCommand(0xC1U);
    LcdWriteParameter(0x41U);
    LcdWriteCommand(0xC2U);
    LcdWriteParameter(0x22U);
    LcdWriteCommand(0xB7U);
    LcdWriteParameter(0xC6U);
    LcdWriteCommand(0xC5U);
    LcdWriteParameter(0x00U);
    LcdWriteParameter(0x22U);
    LcdWriteParameter(0x80U);
    LcdWriteCommand(0xE0U);
    for (uint32_t index = 0U; index < sizeof(gammaPositive); index++) {
        LcdWriteParameter(gammaPositive[index]);
    }
    LcdWriteCommand(0xE1U);
    for (uint32_t index = 0U; index < sizeof(gammaNegative); index++) {
        LcdWriteParameter(gammaNegative[index]);
    }
    LcdWriteCommand(0x21U);
    LcdWriteCommand(0x3AU);
    LcdWriteParameter(0x55U);
    LcdWriteCommand(0x11U);
    HAL_Delay(120U);
    LcdWriteCommand(0x29U);
    HAL_Delay(50U);
}
