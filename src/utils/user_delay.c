#include "user_delay.h"

#include "stm32h7xx_hal.h"

void UserDelay(uint32_t milliseconds)
{
    HAL_Delay(milliseconds);
}

void UserDelayUs(uint32_t microseconds)
{
    uint32_t cycles = (SystemCoreClock / 1000000U) * microseconds / 5U;

    while (cycles-- != 0U) {
        __NOP();
    }
}

void PretendDoingSomething(uint32_t value)
{
    (void)value;
}
