#include "drv_inner_flash.h"

#include <string.h>

#include "flash_layout.h"
#include "main.h"

#define FLASH_WORD_SIZE 32U

static bool RangeValid(uint32_t address, size_t length)
{
    return (address >= APP_FLASH_ADDRESS) &&
           (address <= INTERNAL_FLASH_END) &&
           (length <= (size_t)(INTERNAL_FLASH_END - address));
}

bool InnerFlashEraseApp(size_t firmwareSize)
{
    FLASH_EraseInitTypeDef erase = {0};
    uint32_t sectorError = 0U;
    uint32_t firstSector;
    uint32_t sectorCount;
    HAL_StatusTypeDef status;

    if ((firmwareSize == 0U) || (firmwareSize > APP_FLASH_MAX_SIZE)) {
        return false;
    }

    firstSector = (APP_FLASH_ADDRESS - INTERNAL_FLASH_START) /
                  INTERNAL_FLASH_SECTOR_SIZE;
    sectorCount = ((uint32_t)firmwareSize + INTERNAL_FLASH_SECTOR_SIZE - 1U) /
                  INTERNAL_FLASH_SECTOR_SIZE;

    erase.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase.Banks = FLASH_BANK_1;
    erase.Sector = firstSector;
    erase.NbSectors = sectorCount;
    erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    if (HAL_FLASH_Unlock() != HAL_OK) {
        return false;
    }
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS_BANK1 |
                           FLASH_FLAG_EOP_BANK1);
    status = HAL_FLASHEx_Erase(&erase, &sectorError);
    (void)HAL_FLASH_Lock();
    return status == HAL_OK;
}

bool InnerFlashProgram(uint32_t address, const void *data, size_t length)
{
    const uint8_t *source = data;
    uint8_t flashWord[FLASH_WORD_SIZE] __attribute__((aligned(32)));
    HAL_StatusTypeDef status = HAL_OK;

    if (((address % FLASH_WORD_SIZE) != 0U) ||
            ((data == NULL) && (length != 0U)) ||
            !RangeValid(address, length)) {
        return false;
    }
    if (length == 0U) {
        return true;
    }
    if (HAL_FLASH_Unlock() != HAL_OK) {
        return false;
    }

    while ((length != 0U) && (status == HAL_OK)) {
        size_t chunk = length < FLASH_WORD_SIZE ? length : FLASH_WORD_SIZE;

        memset(flashWord, 0xFF, sizeof(flashWord));
        memcpy(flashWord, source, chunk);
        status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_FLASHWORD, address,
                                   (uint32_t)(uintptr_t)flashWord);
        address += FLASH_WORD_SIZE;
        source += chunk;
        length -= chunk;
    }

    (void)HAL_FLASH_Lock();
    SCB_InvalidateICache();
    SCB_InvalidateDCache();
    return status == HAL_OK;
}
