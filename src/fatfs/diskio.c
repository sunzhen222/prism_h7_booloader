#include "ff.h"
#include "diskio.h"

#include "drv_flash.h"
#include "flash_map.h"

#define DEV_QSPI_FLASH 0U

#if FATFS_FLASH_SECTOR_SIZE != FLASH_SECTOR_BYTES
#error "FatFs sector size must match the external flash erase size"
#endif

static bool RangeValid(LBA_t sector, UINT count)
{
    return (count != 0U) &&
           (sector < FATFS_FLASH_SECTOR_COUNT) &&
           (count <= (FATFS_FLASH_SECTOR_COUNT - sector));
}

static uint32_t Offset(LBA_t sector)
{
    return FLASH_ADDR_FATFS +
           ((uint32_t)sector * FATFS_FLASH_SECTOR_SIZE);
}

DSTATUS disk_status(BYTE drive)
{
    return drive == DEV_QSPI_FLASH ? 0U : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE drive)
{
    return disk_status(drive);
}

DRESULT disk_read(BYTE drive, BYTE *buffer, LBA_t sector, UINT count)
{
    size_t length;

    if ((drive != DEV_QSPI_FLASH) || (buffer == NULL) ||
            !RangeValid(sector, count)) {
        return RES_PARERR;
    }

    length = (size_t)count * FATFS_FLASH_SECTOR_SIZE;
    return FlashRead(Offset(sector), buffer, length) ? RES_OK : RES_ERROR;
}

#if FF_FS_READONLY == 0
DRESULT disk_write(BYTE drive, const BYTE *buffer, LBA_t sector, UINT count)
{
    uint32_t offset;
    size_t length;

    if ((drive != DEV_QSPI_FLASH) || (buffer == NULL) ||
            !RangeValid(sector, count)) {
        return RES_PARERR;
    }

    offset = Offset(sector);
    for (UINT index = 0U; index < count; index++) {
        if (!FlashEraseSector(offset +
                              (index * FATFS_FLASH_SECTOR_SIZE))) {
            return RES_ERROR;
        }
    }

    length = (size_t)count * FATFS_FLASH_SECTOR_SIZE;
    return FlashProgram(offset, buffer, length) ? RES_OK : RES_ERROR;
}
#endif

DRESULT disk_ioctl(BYTE drive, BYTE command, void *buffer)
{
    if (drive != DEV_QSPI_FLASH) {
        return RES_PARERR;
    }

    switch (command) {
    case CTRL_SYNC:
        return RES_OK;

    case GET_SECTOR_COUNT:
        if (buffer != NULL) {
            *(LBA_t *)buffer = FATFS_FLASH_SECTOR_COUNT;
            return RES_OK;
        }
        break;

    case GET_SECTOR_SIZE:
        if (buffer != NULL) {
            *(WORD *)buffer = FATFS_FLASH_SECTOR_SIZE;
            return RES_OK;
        }
        break;

    case GET_BLOCK_SIZE:
        if (buffer != NULL) {
            *(DWORD *)buffer = 1U;
            return RES_OK;
        }
        break;

    default:
        break;
    }

    return RES_PARERR;
}
