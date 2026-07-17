#include "user_assert.h"
#include "cm_backtrace.h"
#include "stdio.h"
#include "stm32h7xx_hal.h"

void ShowAssert(const char *file, uint32_t line)
{
    uint32_t stackPointer;

    printf("assert,file=%s,line=%lu\n", file, (unsigned long)line);
    __asm volatile("mov %0, sp" : "=r"(stackPointer));
    cm_backtrace_assert(stackPointer);
    __disable_irq();

    for (;;) {
    }
}

void assert_failed(uint8_t *file, uint32_t line)
{
    ShowAssert((char *)file, line);
}
