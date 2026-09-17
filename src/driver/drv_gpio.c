#include "drv_gpio.h"

#include "drv_touch.h"
#include "stm32h7xx_hal.h"

void GpioInit(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    __HAL_RCC_GPIOH_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();

    GPIO_InitStruct.Pin = GPIO_PIN_8;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF0_MCO;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* SW3/KEY is connected to PF5 and shorts the signal to ground. */
    GPIO_InitStruct.Pin = GPIO_PIN_5;
    GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    GPIO_InitStruct.Alternate = 0U;
    HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);

    //Set I2S io as low level output to avoid noise on the line
    SetGpioOutput(GPIOA, GPIO_PIN_9, GPIO_PIN_RESET);       //I2S2_CK
    SetGpioOutput(GPIOC, GPIO_PIN_1, GPIO_PIN_RESET);       //I2S2_SDO
    SetGpioOutput(GPIOB, GPIO_PIN_12, GPIO_PIN_RESET);      //I2S2_WS

}

void SetGpioOutput(GPIO_TypeDef *gpio, uint16_t pin, GPIO_PinState pinState)
{
    GPIO_InitTypeDef gpioInit = {0};

    HAL_GPIO_WritePin(gpio, pin, pinState);
    gpioInit.Pin = pin;
    gpioInit.Mode = GPIO_MODE_OUTPUT_PP;
    gpioInit.Pull = GPIO_NOPULL;
    gpioInit.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(gpio, &gpioInit);
}

void SetGpioInput(GPIO_TypeDef *gpio, uint16_t pin, uint32_t pull)
{
    GPIO_InitTypeDef gpioInit = {0};

    gpioInit.Pin = pin;
    gpioInit.Mode = GPIO_MODE_INPUT;
    gpioInit.Pull = pull;
    gpioInit.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(gpio, &gpioInit);
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == GPIO_PIN_12) {
        TouchPadIntHandler();
    }
}
