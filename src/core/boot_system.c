#include "boot_system.h"

#include "drv_flash.h"
#include "stm32h7xx_hal.h"
#include "user_assert.h"

#include <stdio.h>

void PrintResetReason(void)
{
    uint32_t flags = RCC->RSR;

    printf("reset rsr:0x%08lx", (unsigned long)flags);
    if ((flags & RCC_RSR_LPWRRSTF) != 0U) {
        printf(" LPWR");
    }
    if ((flags & RCC_RSR_WWDG1RSTF) != 0U) {
        printf(" WWDG");
    }
    if ((flags & RCC_RSR_IWDG1RSTF) != 0U) {
        printf(" IWDG");
    }
    if ((flags & RCC_RSR_SFTRSTF) != 0U) {
        printf(" SOFT");
    }
    if ((flags & RCC_RSR_PORRSTF) != 0U) {
        printf(" POR");
    }
    if ((flags & RCC_RSR_PINRSTF) != 0U) {
        printf(" PIN");
    }
    if ((flags & RCC_RSR_BORRSTF) != 0U) {
        printf(" BOR");
    }
    printf("\n");
    __HAL_RCC_CLEAR_RESET_FLAGS();
}

void MpuConfig(void)
{
    MPU_Region_InitTypeDef region = {0};

    HAL_MPU_Disable();

    region.Enable = MPU_REGION_ENABLE;
    region.Number = MPU_REGION_NUMBER0;
    region.BaseAddress = 0x00000000U;
    region.Size = MPU_REGION_SIZE_4GB;
    region.SubRegionDisable = 0x87U;
    region.TypeExtField = MPU_TEX_LEVEL0;
    region.AccessPermission = MPU_REGION_NO_ACCESS;
    region.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    region.IsShareable = MPU_ACCESS_SHAREABLE;
    region.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
    region.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    HAL_MPU_ConfigRegion(&region);

    region.Number = MPU_REGION_NUMBER1;
    region.BaseAddress = 0x60000000U;
    region.Size = MPU_REGION_SIZE_64MB;
    region.SubRegionDisable = 0U;
    region.TypeExtField = MPU_TEX_LEVEL0;
    region.AccessPermission = MPU_REGION_FULL_ACCESS;
    region.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    region.IsShareable = MPU_ACCESS_SHAREABLE;
    region.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
    region.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;
    HAL_MPU_ConfigRegion(&region);

    region.Number = MPU_REGION_NUMBER2;
    region.BaseAddress = FLASH_BASE_ADDRESS;
    region.Size = MPU_REGION_SIZE_16MB;
    region.TypeExtField = MPU_TEX_LEVEL1;
    region.AccessPermission = MPU_REGION_PRIV_RO_URO;
    region.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    region.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
    HAL_MPU_ConfigRegion(&region);

    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}

void SystemClockConfig(void)
{
    RCC_OscInitTypeDef oscillator = {0};
    RCC_ClkInitTypeDef clock = {0};

    HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);
    while (!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {
    }

    oscillator.OscillatorType = RCC_OSCILLATORTYPE_HSI |
                                RCC_OSCILLATORTYPE_HSE |
                                RCC_OSCILLATORTYPE_HSI48;
    oscillator.HSEState = RCC_HSE_ON;
    oscillator.HSIState = RCC_HSI_DIV1;
    oscillator.HSI48State = RCC_HSI48_ON;
    oscillator.HSICalibrationValue = 64;
    oscillator.PLL.PLLState = RCC_PLL_ON;
    oscillator.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    oscillator.PLL.PLLM = 1;
    oscillator.PLL.PLLN = 50;
    oscillator.PLL.PLLP = 1;
    oscillator.PLL.PLLQ = 2;
    oscillator.PLL.PLLR = 2;
    oscillator.PLL.PLLRGE = RCC_PLL1VCIRANGE_3;
    oscillator.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
    oscillator.PLL.PLLFRACN = 0;
    ASSERT(HAL_RCC_OscConfig(&oscillator) == HAL_OK);

    clock.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                      RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 |
                      RCC_CLOCKTYPE_D3PCLK1 | RCC_CLOCKTYPE_D1PCLK1;
    clock.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clock.SYSCLKDivider = RCC_SYSCLK_DIV1;
    clock.AHBCLKDivider = RCC_HCLK_DIV2;
    clock.APB3CLKDivider = RCC_APB3_DIV2;
    clock.APB1CLKDivider = RCC_APB1_DIV2;
    clock.APB2CLKDivider = RCC_APB2_DIV2;
    clock.APB4CLKDivider = RCC_APB4_DIV2;
    ASSERT(HAL_RCC_ClockConfig(&clock, FLASH_LATENCY_2) == HAL_OK);

    __HAL_RCC_SYSCFG_CLK_ENABLE();
}
