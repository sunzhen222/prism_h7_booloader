#include "firmware_update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "crc.h"
#include "ctaes.h"
#include "draw_on_lcd.h"
#include "drv_inner_flash.h"
#include "drv_lcd.h"
#include "ff.h"
#include "flash_layout.h"
#include "main.h"
#include "ota_key.h"
#include "quicklz.h"
#include "reduced_gl.h"
#include "user_fs.h"

#define MAX_HEADER_SIZE 4096
#define FILE_MARK_MCU_FIRMWARE "~update!"
#define FILE_UNIT_SIZE (0x4000 + 16)
#define DATA_UNIT_SIZE 0x4000

LV_FONT_DECLARE(lv_font_montserrat_14)

typedef enum {
    PAYLOAD_VERIFY,
    PAYLOAD_INSTALL,
} PayloadOperation_t;

static uint8_t g_fileUnit[FILE_UNIT_SIZE];
static uint8_t g_dataUnit[DATA_UNIT_SIZE];

static bool ReadOtaInfo(const char *path, OtaFileInfo_t *info,
                        uint32_t *payloadOffset);
static bool ValidateOtaInfo(const char *path, const OtaFileInfo_t *info,
                            uint32_t payloadOffset);
static bool EraseApp(uint32_t firmwareSize);
static bool ProcessPayload(const char *path, const OtaFileInfo_t *info,
                           uint32_t payloadOffset,
                           PayloadOperation_t operation);
static void ShowProgress(uint32_t percent, uint32_t *lastPercent);
static bool HexToBytes(const char *text, uint8_t *bytes, size_t byteCount);
static uint32_t JsonUint(const cJSON *root, const char *name);
static bool JsonString(const cJSON *root, const char *name, char *value,
                       size_t valueSize);
static void DeleteUpdate(const char *path);

void FirmwareUpdate(char *filePath)
{
    OtaFileInfo_t info = {0};
    uint32_t payloadOffset = 0;

    if (!ReadOtaInfo(filePath, &info, &payloadOffset)) {
        return;
    }
    if (!ValidateOtaInfo(filePath, &info, payloadOffset)) {
        printf("invalid update file\n");
        DeleteUpdate(filePath);
        return;
    }

    LcdInit();
    DrawStringOnLcd(140, 120, "Verify", _COLOR_MAKE(255, 255, 255),
                    &lv_font_montserrat_14);
    if (!ProcessPayload(filePath, &info, payloadOffset, PAYLOAD_VERIFY)) {
        printf("update verification failed\n");
        DrawStringOnLcd(120, 120, "Verify Failed",
                        _COLOR_MAKE(255, 0, 0),
                        &lv_font_montserrat_14);
        DeleteUpdate(filePath);
        HAL_Delay(2000);
        NVIC_SystemReset();
        return;
    }

    LcdClearArea(60, 120, 260, 200, 0);
    DrawStringOnLcd(135, 120, "Erasing",
                    _COLOR_MAKE(255, 255, 255),
                    &lv_font_montserrat_14);
    if (!EraseApp(info.originalFileSize)) {
        printf("update erase failed\n");
        LcdClearArea(60, 120, 260, 200, 0);
        DrawStringOnLcd(125, 120, "Erase Failed",
                        _COLOR_MAKE(255, 0, 0),
                        &lv_font_montserrat_14);
        DeleteUpdate(filePath);
        HAL_Delay(2000);
        NVIC_SystemReset();
        return;
    }

    LcdClearArea(60, 120, 260, 200, 0);
    DrawStringOnLcd(130, 120, "Installing",
                    _COLOR_MAKE(255, 255, 255),
                    &lv_font_montserrat_14);
    if (!ProcessPayload(filePath, &info, payloadOffset, PAYLOAD_INSTALL)) {
        printf("update installation failed\n");
        LcdClearArea(60, 120, 260, 200, 0);
        DrawStringOnLcd(120, 120, "Install Failed",
                        _COLOR_MAKE(255, 0, 0),
                        &lv_font_montserrat_14);
        DeleteUpdate(filePath);
        HAL_Delay(2000);
        NVIC_SystemReset();
        return;
    }

    printf("update installed successfully\n");
    DeleteUpdate(filePath);
    NVIC_SystemReset();
}

static bool ReadOtaInfo(const char *path, OtaFileInfo_t *info,
                        uint32_t *payloadOffset)
{
    FIL file;
    FRESULT result;
    UINT bytesRead;
    uint32_t headerSize;
    char *header = NULL;
    cJSON *root = NULL;
    bool success = false;

    result = f_open(&file, path, FA_OPEN_EXISTING | FA_READ);
    if (result == FR_NO_FILE) {
        return false;
    }
    if (result != FR_OK) {
        FatfsError(result);
        return false;
    }

    do {
        result = f_read(&file, &headerSize, sizeof(headerSize), &bytesRead);
        if ((result != FR_OK) || (bytesRead != sizeof(headerSize)) ||
                (headerSize == 0) || (headerSize > MAX_HEADER_SIZE)) {
            break;
        }

        header = malloc(headerSize + 1);
        if (header == NULL) {
            break;
        }
        result = f_read(&file, header, headerSize, &bytesRead);
        if ((result != FR_OK) || (bytesRead != headerSize)) {
            break;
        }
        header[headerSize] = '\0';
        root = cJSON_Parse(header);
        if (root == NULL) {
            break;
        }

        if (!JsonString(root, "mark", info->mark, sizeof(info->mark))) {
            break;
        }
        info->fileSize = JsonUint(root, "fileSize");
        info->originalFileSize = JsonUint(root, "originalFileSize");
        info->crc32 = JsonUint(root, "crc32");
        info->originalCrc32 = JsonUint(root, "originalCrc32");
        info->encode = JsonUint(root, "encode");
        info->encodeUnit = JsonUint(root, "encodeUnit");
        info->encrypt = JsonUint(root, "encrypt");
        info->originalBriefSize = JsonUint(root, "originalBriefSize");
        info->originalBriefCrc32 = JsonUint(root, "originalBriefCrc32");
        *payloadOffset = sizeof(headerSize) + headerSize + 1;
        success = true;
    } while (false);

    cJSON_Delete(root);
    free(header);
    (void)f_close(&file);
    return success;
}

static bool ValidateOtaInfo(const char *path, const OtaFileInfo_t *info,
                            uint32_t payloadOffset)
{
    FIL file;
    FRESULT result = f_open(&file, path, FA_OPEN_EXISTING | FA_READ);
    uint32_t totalSize;

    if (result != FR_OK) {
        return false;
    }
    totalSize = (uint32_t)f_size(&file);
    (void)f_close(&file);

    printf("update payload=%lu bytes, firmware=%lu bytes\n",
           (unsigned long)info->fileSize,
           (unsigned long)info->originalFileSize);
    return (strcmp(info->mark, FILE_MARK_MCU_FIRMWARE) == 0) &&
           (info->fileSize != 0) &&
           (totalSize == payloadOffset + info->fileSize) &&
           (info->originalFileSize != 0) &&
           (info->originalFileSize <= APP_FLASH_MAX_SIZE) &&
           (info->encode == 1) &&
           (info->encodeUnit <= DATA_UNIT_SIZE) &&
           (info->encrypt <= 1);
}

static bool ProcessPayload(const char *path, const OtaFileInfo_t *info,
                           uint32_t payloadOffset,
                           PayloadOperation_t operation)
{
    FIL file;
    FRESULT result;
    UINT bytesRead;
    uint32_t fileOffset = payloadOffset;
    uint32_t fileEnd = payloadOffset + info->fileSize;
    uint32_t compressedCrc = 0;
    uint32_t originalCrc = 0;
    uint32_t outputSize = 0;
    uint32_t writeAddress = APP_FLASH_ADDRESS;
    uint32_t lastPercent = 101;
    qlz_state_decompress state = {0};
    uint8_t key[32];
    uint8_t iv[16];
    AES256_CBC_ctx aes;

    if (!HexToBytes(OTA_KEY_HEX, key, sizeof(key)) ||
            !HexToBytes(OTA_IV_HEX, iv, sizeof(iv))) {
        return false;
    }

    result = f_open(&file, path, FA_OPEN_EXISTING | FA_READ);
    if ((result != FR_OK) || (f_lseek(&file, payloadOffset) != FR_OK)) {
        return false;
    }

    DrawProgressBarOnLcd(60, 160, 200, 9, 0,
                         _COLOR_MAKE(50, 50, 50));
    ShowProgress(0, &lastPercent);

    for (uint32_t chunkIndex = 0; fileOffset < fileEnd; chunkIndex++) {
        uint32_t compressedSize;
        uint32_t decompressedSize;
        uint32_t payloadSize;
        uint32_t storedPayloadSize;
        uint32_t realSize;

        result = f_read(&file, g_fileUnit, 16, &bytesRead);
        if ((result != FR_OK) || (bytesRead != 16)) {
            printf("chunk %lu: header read failed at offset=%lu, "
                   "result=%d, bytesRead=%u\n",
                   (unsigned long)chunkIndex, (unsigned long)fileOffset,
                   (int)result, (unsigned int)bytesRead);
            goto failed;
        }
        compressedCrc = crc32_ieee(compressedCrc, g_fileUnit, bytesRead);
        fileOffset += bytesRead;

        if (info->encrypt != 0) {
            AES256_CBC_init(&aes, key, iv);
            AES256_CBC_decrypt(&aes, 1, g_fileUnit, g_fileUnit);
        }

        if (((g_fileUnit[0] & 0xC0) != 0x40) ||
                (((g_fileUnit[0] >> 2) & 0x03) !=
                 QLZ_COMPRESSION_LEVEL) ||
                (((g_fileUnit[0] >> 4) & 0x03) !=
                 (QLZ_STREAMING_BUFFER == 0 ? 0 :
                  (QLZ_STREAMING_BUFFER == 100000 ? 1 :
                   (QLZ_STREAMING_BUFFER == 1000000 ? 2 : 3))))) {
            printf("chunk %lu: quicklz header mismatch, flags=0x%02x, "
                   "expectedLevel=%u, expectedStream=%u\n",
                   (unsigned long)chunkIndex,
                   (unsigned int)g_fileUnit[0],
                   (unsigned int)QLZ_COMPRESSION_LEVEL,
                   (unsigned int)(QLZ_STREAMING_BUFFER == 0 ? 0 :
                                  (QLZ_STREAMING_BUFFER == 100000 ? 1 :
                                   (QLZ_STREAMING_BUFFER == 1000000 ? 2 :
                                    3))));
            goto failed;
        }

        compressedSize = qlz_size_compressed((char *)g_fileUnit);
        decompressedSize = qlz_size_decompressed((char *)g_fileUnit);
        if ((compressedSize < 16) || (compressedSize > FILE_UNIT_SIZE) ||
                (decompressedSize == 0) ||
                (decompressedSize > DATA_UNIT_SIZE)) {
            printf("chunk %lu: invalid header at offset=%lu, "
                   "compressedSize=%lu, decompressedSize=%lu\n",
                   (unsigned long)chunkIndex, (unsigned long)fileOffset,
                   (unsigned long)compressedSize,
                   (unsigned long)decompressedSize);
            goto failed;
        }

        payloadSize = compressedSize - 16;
        storedPayloadSize = payloadSize;
        if (info->encrypt != 0) {
            storedPayloadSize = ((payloadSize + 15) / 16) * 16;
            if ((payloadSize % 16) == 0) {
                storedPayloadSize += 16;
            }
        }
        if ((storedPayloadSize > (FILE_UNIT_SIZE - 16)) ||
                (storedPayloadSize > (fileEnd - fileOffset))) {
            printf("chunk %lu: payload size overflow at offset=%lu, "
                   "storedPayloadSize=%lu, remaining=%lu\n",
                   (unsigned long)chunkIndex, (unsigned long)fileOffset,
                   (unsigned long)storedPayloadSize,
                   (unsigned long)(fileEnd - fileOffset));
            goto failed;
        }

        result = f_read(&file, g_fileUnit + 16, storedPayloadSize,
                        &bytesRead);
        if ((result != FR_OK) || (bytesRead != storedPayloadSize)) {
            printf("chunk %lu: payload read failed at offset=%lu, "
                   "result=%d, bytesRead=%u, expected=%lu\n",
                   (unsigned long)chunkIndex, (unsigned long)fileOffset,
                   (int)result, (unsigned int)bytesRead,
                   (unsigned long)storedPayloadSize);
            goto failed;
        }
        compressedCrc = crc32_ieee(compressedCrc, g_fileUnit + 16,
                                   bytesRead);
        fileOffset += bytesRead;

        if ((info->encrypt != 0) && (payloadSize != 0)) {
            uint32_t blocks = (payloadSize + 15) / 16;
            AES256_CBC_decrypt(&aes, blocks, g_fileUnit + 16,
                               g_fileUnit + 16);
        }

        realSize = (uint32_t)qlz_decompress((char *)g_fileUnit,
                                            g_dataUnit, &state);
        if ((realSize != decompressedSize) ||
                (outputSize > info->originalFileSize) ||
                (realSize > (info->originalFileSize - outputSize))) {
            printf("chunk %lu: decompress mismatch, realSize=%lu, "
                   "decompressedSize=%lu, outputSize=%lu, "
                   "originalFileSize=%lu\n",
                   (unsigned long)chunkIndex, (unsigned long)realSize,
                   (unsigned long)decompressedSize,
                   (unsigned long)outputSize,
                   (unsigned long)info->originalFileSize);
            goto failed;
        }
        if (((fileOffset < fileEnd) && (realSize != info->encodeUnit)) ||
                ((operation == PAYLOAD_INSTALL) &&
                 ((writeAddress % 32) != 0))) {
            printf("chunk %lu: unit size mismatch, realSize=%lu, "
                   "encodeUnit=%lu, program=%d, writeAddress=0x%08lx\n",
                   (unsigned long)chunkIndex, (unsigned long)realSize,
                   (unsigned long)info->encodeUnit,
                   operation == PAYLOAD_INSTALL,
                   (unsigned long)writeAddress);
            goto failed;
        }
        originalCrc = crc32_ieee(originalCrc, g_dataUnit, realSize);

        if (operation == PAYLOAD_INSTALL) {
            if (!InnerFlashProgram(writeAddress, g_dataUnit, realSize)) {
                printf("chunk %lu: flash program failed at address=0x%08lx, "
                       "size=%lu\n",
                       (unsigned long)chunkIndex,
                       (unsigned long)writeAddress,
                       (unsigned long)realSize);
                goto failed;
            }
        }
        writeAddress += realSize;
        outputSize += realSize;

        if (operation == PAYLOAD_INSTALL) {
            ShowProgress(outputSize * 100 / info->originalFileSize,
                         &lastPercent);
        } else {
            ShowProgress((fileOffset - payloadOffset) * 100 /
                         info->fileSize,
                         &lastPercent);
        }
    }

    (void)f_close(&file);
    printf("payload crc=0x%08lx, firmware crc=0x%08lx\n",
           (unsigned long)compressedCrc, (unsigned long)originalCrc);
    if (outputSize != info->originalFileSize) {
        printf("output size mismatch: outputSize=%lu, expected=%lu\n",
               (unsigned long)outputSize,
               (unsigned long)info->originalFileSize);
    }
    if (compressedCrc != info->crc32) {
        printf("payload crc mismatch: computed=0x%08lx, expected=0x%08lx\n",
               (unsigned long)compressedCrc, (unsigned long)info->crc32);
    }
    if (originalCrc != info->originalCrc32) {
        printf("firmware crc mismatch: computed=0x%08lx, expected=0x%08lx\n",
               (unsigned long)originalCrc,
               (unsigned long)info->originalCrc32);
    }
    return (outputSize == info->originalFileSize) &&
           (compressedCrc == info->crc32) &&
           (originalCrc == info->originalCrc32);

failed:
    (void)f_close(&file);
    return false;
}

static bool EraseApp(uint32_t firmwareSize)
{
    uint32_t sectorCount;
    uint32_t lastPercent = 101;

    if ((firmwareSize == 0) || (firmwareSize > APP_FLASH_MAX_SIZE)) {
        return false;
    }
    sectorCount = (firmwareSize + INTERNAL_FLASH_SECTOR_SIZE - 1) /
                  INTERNAL_FLASH_SECTOR_SIZE;

    DrawProgressBarOnLcd(60, 160, 200, 9, 0,
                         _COLOR_MAKE(50, 50, 50));
    ShowProgress(0, &lastPercent);

    for (uint32_t sectorIndex = 0; sectorIndex < sectorCount;
            sectorIndex++) {
        uint32_t address = APP_FLASH_ADDRESS +
                           sectorIndex * INTERNAL_FLASH_SECTOR_SIZE;

        if (!InnerFlashEraseSector(address)) {
            printf("flash erase failed at address=0x%08lx\n",
                   (unsigned long)address);
            return false;
        }
        ShowProgress((sectorIndex + 1) * 100 / sectorCount,
                     &lastPercent);
    }

    return true;
}

static void ShowProgress(uint32_t percent, uint32_t *lastPercent)
{
    char percentText[16];

    if (percent == *lastPercent) {
        return;
    }
    (void)snprintf(percentText, sizeof(percentText), "%lu%%",
                   (unsigned long)percent);
    DrawProgressBarOnLcd(60, 160, 200, 9, (uint8_t)percent,
                         _COLOR_MAKE(0xF0, 0x84, 0x08));
    LcdClearArea(150, 180, 240, 200, 0);
    DrawStringOnLcd(150, 180, percentText,
                    _COLOR_MAKE(255, 255, 255),
                    &lv_font_montserrat_14);
    *lastPercent = percent;
}

static bool HexToBytes(const char *text, uint8_t *bytes, size_t byteCount)
{
    for (size_t index = 0; index < byteCount; index++) {
        char pair[3] = {text[index * 2], text[index * 2 + 1], '\0'};
        char *end;
        unsigned long value = strtoul(pair, &end, 16);

        if ((end != &pair[2]) || (value > 0xFF)) {
            return false;
        }
        bytes[index] = (uint8_t)value;
    }
    return text[byteCount * 2] == '\0';
}

static uint32_t JsonUint(const cJSON *root, const char *name)
{
    const cJSON *item = cJSON_GetObjectItem((cJSON *)root, name);

    return ((item != NULL) && (item->type == cJSON_Number)) ?
           (uint32_t)item->valuedouble : 0;
}

static bool JsonString(const cJSON *root, const char *name, char *value,
                       size_t valueSize)
{
    const cJSON *item = cJSON_GetObjectItem((cJSON *)root, name);
    size_t length;

    if ((item == NULL) || (item->type != cJSON_String) ||
            (item->valuestring == NULL)) {
        return false;
    }
    length = strlen(item->valuestring);
    if (length >= valueSize) {
        return false;
    }
    memcpy(value, item->valuestring, length + 1);
    return true;
}

static void DeleteUpdate(const char *path)
{
    FRESULT result = f_unlink(path);

    printf("delete %s, result=%u\n", path, (unsigned int)result);
}
