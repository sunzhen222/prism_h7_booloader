#ifndef DRV_INNER_FLASH_H
#define DRV_INNER_FLASH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool InnerFlashEraseApp(size_t firmwareSize);
bool InnerFlashProgram(uint32_t address, const void *data, size_t length);

#endif
