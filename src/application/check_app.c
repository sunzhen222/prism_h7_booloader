#include "check_app.h"

#include "flash_layout.h"

static bool AddressInRange(uint32_t address, uint32_t start, uint32_t end)
{
    return (address >= start) && (address < end);
}

static bool StackInRange(uint32_t address, uint32_t start, uint32_t end)
{
    return (address >= start) && (address <= end);
}

bool AppVectorValid(uint32_t stackPointer, uint32_t resetHandler)
{
    bool stackValid;
    uint32_t resetAddress = resetHandler & ~1U;

    stackValid = StackInRange(stackPointer, 0x20000000U, 0x20020000U) ||
                 StackInRange(stackPointer, 0x24000000U, 0x24020000U) ||
                 StackInRange(stackPointer, 0x30000000U, 0x30008000U) ||
                 StackInRange(stackPointer, 0x38000000U, 0x38004000U);

    return stackValid &&
           ((resetHandler & 1U) != 0U) &&
           AddressInRange(resetAddress, APP_FLASH_ADDRESS,
                          INTERNAL_FLASH_END);
}

bool CheckApp(void)
{
    uint32_t stackPointer = *(const uint32_t *)APP_FLASH_ADDRESS;
    uint32_t resetHandler = *(const uint32_t *)(APP_FLASH_ADDRESS + 4U);

    return AppVectorValid(stackPointer, resetHandler);
}
