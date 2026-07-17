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
#include "main.h"
#include "ota_key.h"
#include "quicklz.h"
#include "reduced_gl.h"
#include "user_fs.h"

#define MAX_HEADER_SIZE 4096U
#define FILE_MARK_MCU_FIRMWARE "~update!"
#define FILE_UNIT_SIZE (0x4000U + 16U)
#define DATA_UNIT_SIZE 0x4000U

LV_FONT_DECLARE(lv_font_montserrat_14)

static uint8_t g_fileUnit[FILE_UNIT_SIZE];
static uint8_t g_dataUnit[DATA_UNIT_SIZE];

static bool ReadOtaInfo(const char *path, OtaFileInfo_t *info,
                        uint32_t *payloadOffset);
static bool ValidateOtaInfo(const char *path, const OtaFileInfo_t *info,
                            uint32_t payloadOffset);
static bool ProcessPayload(const char *path, const OtaFileInfo_t *info,
                           uint32_t payloadOffset, bool program);
static bool HexToBytes(const char *text, uint8_t *bytes, size_t byteCount);
static uint32_t JsonUint(const cJSON *root, const char *name);
static bool JsonString(const cJSON *root, const char *name, char *value,
                       size_t valueSize);
static void ShowStatus(const char *text, ReducedGlColor_t color);
static void DeleteUpdate(const char *path);

void FirmwareUpdate(char *filePath)
{
    OtaFileInfo_t info = {0};
    uint32_t payloadOffset = 0U;

    if (!ReadOtaInfo(filePath, &info, &payloadOffset)) {
        return;
    }
    if (!ValidateOtaInfo(filePath, &info, payloadOffset)) {
        printf("invalid update file\n");
        DeleteUpdate(filePath);
        return;
    }

    LcdInit();
    ShowStatus("Verifying update", _COLOR_MAKE(255U, 255U, 255U));
    if (!ProcessPayload(filePath, &info, payloadOffset, false)) {
        printf("update verification failed\n");
        ShowStatus("Verify failed", _COLOR_MAKE(255U, 0U, 0U));
        DeleteUpdate(filePath);
        HAL_Delay(2000U);
        NVIC_SystemReset();
        return;
    }

    ShowStatus("Installing update", _COLOR_MAKE(255U, 255U, 255U));
    if (!InnerFlashEraseApp(info.originalFileSize) ||
            !ProcessPayload(filePath, &info, payloadOffset, true)) {
        printf("update installation failed\n");
        ShowStatus("Install failed", _COLOR_MAKE(255U, 0U, 0U));
        DeleteUpdate(filePath);
        HAL_Delay(2000U);
        NVIC_SystemReset();
        return;
    }

    printf("update installed successfully\n");
    ShowStatus("Update complete", _COLOR_MAKE(0U, 255U, 0U));
    DeleteUpdate(filePath);
    HAL_Delay(500U);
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
                (headerSize == 0U) || (headerSize > MAX_HEADER_SIZE)) {
            break;
        }

        header = malloc(headerSize + 1U);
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
        *payloadOffset = sizeof(headerSize) + headerSize + 1U;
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
           (info->fileSize != 0U) &&
           (totalSize == payloadOffset + info->fileSize) &&
           (info->originalFileSize != 0U) &&
           (info->originalFileSize <= APP_FLASH_MAX_SIZE) &&
           (info->encode == 1U) &&
           (info->encodeUnit <= DATA_UNIT_SIZE) &&
           (info->encrypt <= 1U);
}

static bool ProcessPayload(const char *path, const OtaFileInfo_t *info,
                           uint32_t payloadOffset, bool program)
{
    FIL file;
    FRESULT result;
    UINT bytesRead;
    uint32_t fileOffset = payloadOffset;
    uint32_t fileEnd = payloadOffset + info->fileSize;
    uint32_t compressedCrc = 0U;
    uint32_t originalCrc = 0U;
    uint32_t outputSize = 0U;
    uint32_t writeAddress = APP_FLASH_ADDRESS;
    uint32_t lastPercent = 101U;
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

    DrawProgressBarOnLcd(60U, 160U, 200U, 9U, 0U,
                         _COLOR_MAKE(50U, 50U, 50U));

    for (uint32_t chunkIndex = 0U; fileOffset < fileEnd; chunkIndex++) {
        uint32_t compressedSize;
        uint32_t decompressedSize;
        uint32_t payloadSize;
        uint32_t storedPayloadSize;
        uint32_t realSize;

        result = f_read(&file, g_fileUnit, 16U, &bytesRead);
        if ((result != FR_OK) || (bytesRead != 16U)) {
            printf("chunk %lu: header read failed at offset=%lu, "
                   "result=%d, bytesRead=%u\n",
                   (unsigned long)chunkIndex, (unsigned long)fileOffset,
                   (int)result, (unsigned int)bytesRead);
            goto failed;
        }
        compressedCrc = crc32_ieee(compressedCrc, g_fileUnit, bytesRead);
        fileOffset += bytesRead;

        if (info->encrypt != 0U) {
            AES256_CBC_init(&aes, key, iv);
            AES256_CBC_decrypt(&aes, 1U, g_fileUnit, g_fileUnit);
        }

        if (((g_fileUnit[0] & 0xC0U) != 0x40U) ||
                (((g_fileUnit[0] >> 2U) & 0x03U) !=
                 QLZ_COMPRESSION_LEVEL) ||
                (((g_fileUnit[0] >> 4U) & 0x03U) !=
                 (QLZ_STREAMING_BUFFER == 0 ? 0U :
                  (QLZ_STREAMING_BUFFER == 100000 ? 1U :
                   (QLZ_STREAMING_BUFFER == 1000000 ? 2U : 3U))))) {
            printf("chunk %lu: quicklz header mismatch, flags=0x%02x, "
                   "expectedLevel=%u, expectedStream=%u\n",
                   (unsigned long)chunkIndex,
                   (unsigned int)g_fileUnit[0],
                   (unsigned int)QLZ_COMPRESSION_LEVEL,
                   (unsigned int)(QLZ_STREAMING_BUFFER == 0 ? 0U :
                                  (QLZ_STREAMING_BUFFER == 100000 ? 1U :
                                   (QLZ_STREAMING_BUFFER == 1000000 ? 2U :
                                    3U))));
            goto failed;
        }

        compressedSize = qlz_size_compressed((char *)g_fileUnit);
        decompressedSize = qlz_size_decompressed((char *)g_fileUnit);
        if ((compressedSize < 16U) || (compressedSize > FILE_UNIT_SIZE) ||
                (decompressedSize == 0U) ||
                (decompressedSize > DATA_UNIT_SIZE)) {
            printf("chunk %lu: invalid header at offset=%lu, "
                   "compressedSize=%lu, decompressedSize=%lu\n",
                   (unsigned long)chunkIndex, (unsigned long)fileOffset,
                   (unsigned long)compressedSize,
                   (unsigned long)decompressedSize);
            goto failed;
        }

        payloadSize = compressedSize - 16U;
        storedPayloadSize = payloadSize;
        if (info->encrypt != 0U) {
            storedPayloadSize = ((payloadSize + 15U) / 16U) * 16U;
            if ((payloadSize % 16U) == 0U) {
                storedPayloadSize += 16U;
            }
        }
        if ((storedPayloadSize > (FILE_UNIT_SIZE - 16U)) ||
                (storedPayloadSize > (fileEnd - fileOffset))) {
            printf("chunk %lu: payload size overflow at offset=%lu, "
                   "storedPayloadSize=%lu, remaining=%lu\n",
                   (unsigned long)chunkIndex, (unsigned long)fileOffset,
                   (unsigned long)storedPayloadSize,
                   (unsigned long)(fileEnd - fileOffset));
            goto failed;
        }

        result = f_read(&file, g_fileUnit + 16U, storedPayloadSize,
                        &bytesRead);
        if ((result != FR_OK) || (bytesRead != storedPayloadSize)) {
            printf("chunk %lu: payload read failed at offset=%lu, "
                   "result=%d, bytesRead=%u, expected=%lu\n",
                   (unsigned long)chunkIndex, (unsigned long)fileOffset,
                   (int)result, (unsigned int)bytesRead,
                   (unsigned long)storedPayloadSize);
            goto failed;
        }
        compressedCrc = crc32_ieee(compressedCrc, g_fileUnit + 16U,
                                   bytesRead);
        fileOffset += bytesRead;

        if ((info->encrypt != 0U) && (payloadSize != 0U)) {
            uint32_t blocks = (payloadSize + 15U) / 16U;
            AES256_CBC_decrypt(&aes, blocks, g_fileUnit + 16U,
                               g_fileUnit + 16U);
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
                (program && ((writeAddress % 32U) != 0U))) {
            printf("chunk %lu: unit size mismatch, realSize=%lu, "
                   "encodeUnit=%lu, program=%d, writeAddress=0x%08lx\n",
                   (unsigned long)chunkIndex, (unsigned long)realSize,
                   (unsigned long)info->encodeUnit, (int)program,
                   (unsigned long)writeAddress);
            goto failed;
        }
        originalCrc = crc32_ieee(originalCrc, g_dataUnit, realSize);

        if (program && !InnerFlashProgram(writeAddress, g_dataUnit,
                                          realSize)) {
            printf("chunk %lu: flash program failed at address=0x%08lx, "
                   "size=%lu\n",
                   (unsigned long)chunkIndex, (unsigned long)writeAddress,
                   (unsigned long)realSize);
            goto failed;
        }
        writeAddress += realSize;
        outputSize += realSize;

        {
            uint32_t percent = (fileOffset - payloadOffset) * 100U /
                               info->fileSize;
            if (percent != lastPercent) {
                DrawProgressBarOnLcd(60U, 160U, 200U, 9U,
                                     (uint8_t)percent,
                                     _COLOR_MAKE(0U, 150U, 255U));
                lastPercent = percent;
            }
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

static bool HexToBytes(const char *text, uint8_t *bytes, size_t byteCount)
{
    for (size_t index = 0U; index < byteCount; index++) {
        char pair[3] = {text[index * 2U], text[index * 2U + 1U], '\0'};
        char *end;
        unsigned long value = strtoul(pair, &end, 16);

        if ((end != &pair[2]) || (value > 0xFFU)) {
            return false;
        }
        bytes[index] = (uint8_t)value;
    }
    return text[byteCount * 2U] == '\0';
}

static uint32_t JsonUint(const cJSON *root, const char *name)
{
    const cJSON *item = cJSON_GetObjectItem((cJSON *)root, name);

    return ((item != NULL) && (item->type == cJSON_Number)) ?
           (uint32_t)item->valuedouble : 0U;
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
    memcpy(value, item->valuestring, length + 1U);
    return true;
}

static void ShowStatus(const char *text, ReducedGlColor_t color)
{
    LcdClearArea(0U, 100U, LCD_DISPLAY_WIDTH - 1U, 210U, 0U);
    DrawStringOnLcd(80U, 120U, text, color, &lv_font_montserrat_14);
}

static void DeleteUpdate(const char *path)
{
    FRESULT result = f_unlink(path);

    printf("delete %s, result=%u\n", path, (unsigned int)result);
}
