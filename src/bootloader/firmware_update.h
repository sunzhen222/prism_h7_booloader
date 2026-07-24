#ifndef FIRMWARE_UPDATE_H
#define FIRMWARE_UPDATE_H

#include <stdbool.h>
#include <stdint.h>

#include "flash_layout.h"

#define OTA_FILE_INFO_MARK_MAX_LEN 32U
#define OTA_FILE_INFO_PATH_MAX_LEN 128U

typedef struct {
    char mark[OTA_FILE_INFO_MARK_MAX_LEN];
    uint32_t targetAddress;
    bool targetAddressPresent;
    char targetPath[OTA_FILE_INFO_PATH_MAX_LEN];
    uint32_t fileSize;
    uint32_t originalFileSize;
    uint32_t crc32;
    uint32_t originalCrc32;
    uint32_t encode;
    uint32_t encodeUnit;
    uint32_t encrypt;
    uint32_t originalBriefSize;
    uint32_t originalBriefCrc32;
} OtaFileInfo_t;

void FirmwareUpdate(char *filePath);

#endif
