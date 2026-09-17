#include "stm32h7xx_hal.h"

#include <stdbool.h>
#include <stdio.h>

#include "boot_system.h"
#include "check_app.h"
#include "cm_backtrace.h"
#include "drv_flash.h"
#include "drv_gpio.h"
#include "drv_uart.h"
#include "firmware_update.h"
#include "recovery_mode.h"
#include "software_version.h"
#include "user_assert.h"
#include "user_fs.h"

#define UPDATE_FILE_PATH "0:update.bin"
#define RECOVERY_KEY_PORT GPIOF
#define RECOVERY_KEY_PIN  GPIO_PIN_5
#define RECOVERY_HOLD_MS  1000U
#define RECOVERY_SAMPLE_MS 10U

static bool RecoveryKeyHeld(void);
static void JumpToApp(void) __attribute__((noreturn));

int main(void)
{
    MpuConfig();
    HAL_Init();
    SystemClockConfig();
    GpioInit();
    UartInit();
    cm_backtrace_init("prism_h7_bootloader", "prism_h7",
                      GetSoftwareVersionString());

    printf("\nprism_h7 bootloader\n");
    PrintResetReason();

    if (RecoveryKeyHeld()) {
        RecoveryMode();
    }

    FlashInit();
    FsMount();
    FirmwareUpdate(UPDATE_FILE_PATH);

    if (!CheckApp()) {
        printf("app validation failed\n");
        RecoveryMode();
    }

    JumpToApp();
}

static bool RecoveryKeyHeld(void)
{
    for (uint32_t elapsed = 0U; elapsed < RECOVERY_HOLD_MS;
            elapsed += RECOVERY_SAMPLE_MS) {
        if (HAL_GPIO_ReadPin(RECOVERY_KEY_PORT,
                             RECOVERY_KEY_PIN) != GPIO_PIN_RESET) {
            return false;
        }
        HAL_Delay(RECOVERY_SAMPLE_MS);
    }

    printf("recovery key held for one second\n");
    return true;
}

static void JumpToApp(void)
{
    uint32_t stackPointer = *(const uint32_t *)APP_FLASH_ADDRESS;
    uint32_t resetHandler = *(const uint32_t *)(APP_FLASH_ADDRESS + 4U);
    void (*appResetHandler)(void) = (void (*)(void))resetHandler;

    if (!AppVectorValid(stackPointer, resetHandler)) {
        printf("app vector is invalid\n");
        RecoveryMode();
    }

    printf("jump to app at 0x%08lx\n", (unsigned long)APP_FLASH_ADDRESS);
    HAL_Delay(10U);

    HAL_RCC_DeInit();
    HAL_DeInit();
    __disable_irq();
    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL = 0U;
    for (uint32_t index = 0U; index < 8U; index++) {
        NVIC->ICER[index] = 0xFFFFFFFFU;
        NVIC->ICPR[index] = 0xFFFFFFFFU;
    }
    SCB->VTOR = APP_FLASH_ADDRESS;
    __set_CONTROL(0U);
    __set_MSP(stackPointer);
    __DSB();
    __ISB();
    __enable_irq();
    appResetHandler();

    for (;;) {
    }
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *timer)
{
    if (timer->Instance == TIM2) {
        HAL_IncTick();
    }
}
