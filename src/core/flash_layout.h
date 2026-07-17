#ifndef FLASH_LAYOUT_H
#define FLASH_LAYOUT_H

#include <stdint.h>

/* Provisional until the bootloader size is measured and the final partition is
 * approved. The application project has not been relocated yet. */
#ifndef APP_FLASH_ADDRESS
#define APP_FLASH_ADDRESS 0x08020000U
#endif

#define INTERNAL_FLASH_START 0x08000000U
#define INTERNAL_FLASH_END   0x08100000U
#define INTERNAL_FLASH_SIZE  (INTERNAL_FLASH_END - INTERNAL_FLASH_START)
#define INTERNAL_FLASH_SECTOR_SIZE 0x00020000U
#define APP_FLASH_MAX_SIZE   (INTERNAL_FLASH_END - APP_FLASH_ADDRESS)

#endif
