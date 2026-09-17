#include "drv_uart.h"

#include "stm32h7xx_hal.h"
#include "user_assert.h"

UART_HandleTypeDef huart1;

void UartInit(void)
{
    GPIO_InitTypeDef gpio = {0};
    RCC_PeriphCLKInitTypeDef clock = {0};

    clock.PeriphClockSelection = RCC_PERIPHCLK_USART1;
    clock.Usart16ClockSelection = RCC_USART16910CLKSOURCE_D2PCLK2;
    ASSERT(HAL_RCCEx_PeriphCLKConfig(&clock) == HAL_OK);

    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    gpio.Pin = GPIO_PIN_14 | GPIO_PIN_15;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF4_USART1;
    HAL_GPIO_Init(GPIOB, &gpio);

    huart1.Instance = USART1;
    huart1.Init.BaudRate = 921600;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    huart1.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
    huart1.Init.ClockPrescaler = UART_PRESCALER_DIV1;
    huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
    ASSERT(HAL_UART_Init(&huart1) == HAL_OK);
    ASSERT(HAL_UARTEx_DisableFifoMode(&huart1) == HAL_OK);
}

void UartStart(void)
{
}

int _write(int file, char *buffer, int size)
{
    (void)file;
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)buffer,
                            (uint16_t)size, 1000U);
    return size;
}
