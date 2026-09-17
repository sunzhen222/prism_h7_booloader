#include "firmware_update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "crc.h"
#include "ctaes.h"
#include "draw_on_lcd.h"
#include "drv_flash.h"
#include "drv_inner_flash.h"
#include "drv_lcd.h"
#include "ff.h"
#include "flash_layout.h"
#include "flash_map.h"
#include "stm32h7xx_hal.h"
#include "ota_key.h"
#include "quicklz.h"
#include "reduced_gl.h"
#include "user_fs.h"

#define MAX_HEADER_SIZE 4096
#define MAX_OTA_SEGMENTS 8
#define FILE_MARK_MCU "~update!"
#define FILE_MARK_FILE "~file!"
#define FILE_UNIT_SIZE (0x4000 + 16)
#define DATA_UNIT_SIZE 0x4000

LV_FONT_DECLARE(lv_font_montserrat_14)

typedef enum {
    PAYLOAD_VERIFY,
    PAYLOAD_INSTALL,
} PayloadOperation_t;

typedef enum {
    OTA_TARGET_INNER_FLASH,
    OTA_TARGET_EXTERNAL_FLASH,
    OTA_TARGET_FILE,
} OtaTargetType_t;

typedef struct {
    OtaFileInfo_t info;
    uint32_t segmentOffset;
    uint32_t payloadOffset;
    uint32_t nextOffset;
    OtaTargetType_t targetType;
} OtaSegment_t;

static uint8_t g_fileUnit[FILE_UNIT_SIZE];
static uint8_t g_dataUnit[DATA_UNIT_SIZE];
static OtaSegment_t g_segments[MAX_OTA_SEGMENTS];

static bool ReadSegments(const char *path, uint32_t *segmentCount,
                         bool *fileFound);
static bool ReadOtaInfo(FIL *file, uint32_t segmentOffset,
                        OtaFileInfo_t *info, uint32_t *payloadOffset);
static bool ValidateSegment(OtaSegment_t *segment, uint32_t totalSize);
static bool ProcessPayload(const char *path, const OtaSegment_t *segment,
                           PayloadOperation_t operation);
static bool TargetMatches(const OtaSegment_t *segment);
static bool EraseTarget(const OtaSegment_t *segment);
static bool WriteTarget(const OtaSegment_t *segment, uint32_t address,
                        const uint8_t *data, uint32_t length,
                        FIL *targetFile);
static bool AddressRangeValid(uint32_t address, uint32_t length,
                              uint32_t start, uint32_t end);
static bool NormalizeTargetPath(char *path, size_t pathSize);
static bool IsUpdateFilePath(const char *path);
static bool StringEqualIgnoreCase(const char *first, const char *second);
static void ShowStage(const char *stage, uint32_t segmentNumber);
static void ShowFailure(const char *message);
static void ShowProgress(uint32_t percent, uint32_t *lastPercent);
static bool HexToBytes(const char *text, uint8_t *bytes, size_t byteCount);
static uint32_t JsonUint(const cJSON *root, const char *name);
static bool JsonOptionalUint(const cJSON *root, const char *name,
                             uint32_t *value, bool *present);
static bool JsonString(const cJSON *root, const char *name, char *value,
                       size_t valueSize);
static bool JsonOptionalString(const cJSON *root, const char *name,
                               char *value, size_t valueSize);
static void DeleteUpdate(const char *path);

void FirmwareUpdate(char *filePath)
{
    uint32_t segmentCount = 0;
    bool fileFound = false;
    bool readOk;

    readOk = ReadSegments(filePath, &segmentCount, &fileFound);
    if (!fileFound) {
        return;
    }
    if (!readOk) {
        printf("invalid update file\n");
        DeleteUpdate(filePath);
        return;
    }

    LcdInit();
    for (uint32_t index = 0; index < segmentCount; index++) {
        bool verifyOk;

        ShowStage("Verifying", index + 1);
        verifyOk = ProcessPayload(filePath, &g_segments[index],
                                  PAYLOAD_VERIFY);
        if (!verifyOk) {
            printf("update segment %lu verification failed\n",
                   (unsigned long)(index + 1));
            ShowFailure("Verify Failed");
            DeleteUpdate(filePath);
            HAL_Delay(2000);
            NVIC_SystemReset();
            return;
        }
    }

    for (uint32_t index = 0; index < segmentCount; index++) {
        OtaSegment_t *segment = &g_segments[index];
        bool targetMatches;

        ShowStage("Checking", index + 1);
        targetMatches = TargetMatches(segment);
        if (targetMatches) {
            printf("update segment %lu already installed\n",
                   (unsigned long)(index + 1));
            ShowStage("Skipping", index + 1);
            continue;
        }

        if (segment->targetType != OTA_TARGET_FILE) {
            bool eraseOk;

            ShowStage("Erasing", index + 1);
            eraseOk = EraseTarget(segment);
            if (!eraseOk) {
                printf("update segment %lu erase failed\n",
                       (unsigned long)(index + 1));
                ShowFailure("Erase Failed");
                HAL_Delay(2000);
                NVIC_SystemReset();
                return;
            }
        }

        ShowStage("Installing", index + 1);
        bool installOk = ProcessPayload(filePath, segment,
                                        PAYLOAD_INSTALL);
        if (!installOk) {
            printf("update segment %lu installation failed\n",
                   (unsigned long)(index + 1));
            ShowFailure("Install Failed");
            HAL_Delay(2000);
            NVIC_SystemReset();
            return;
        }

        targetMatches = TargetMatches(segment);
        if (!targetMatches) {
            printf("update segment %lu readback failed\n",
                   (unsigned long)(index + 1));
            ShowFailure("Readback Failed");
            HAL_Delay(2000);
            NVIC_SystemReset();
            return;
        }
    }

    printf("all update segments installed successfully\n");
    DeleteUpdate(filePath);
    NVIC_SystemReset();
}

static bool ReadSegments(const char *path, uint32_t *segmentCount,
                         bool *fileFound)
{
    FIL file;
    FRESULT result;
    uint32_t totalSize;
    uint32_t segmentOffset = 0;

    *segmentCount = 0;
    *fileFound = false;
    result = f_open(&file, path, FA_OPEN_EXISTING | FA_READ);
    if (result == FR_NO_FILE) {
        return false;
    }
    if (result != FR_OK) {
        FatfsError(result);
        return false;
    }

    *fileFound = true;
    totalSize = (uint32_t)f_size(&file);
    while (segmentOffset < totalSize) {
        OtaSegment_t *segment;
        bool readOk;
        bool valid;

        if (*segmentCount >= MAX_OTA_SEGMENTS) {
            printf("too many update segments\n");
            f_close(&file);
            return false;
        }

        segment = &g_segments[*segmentCount];
        memset(segment, 0, sizeof(*segment));
        segment->segmentOffset = segmentOffset;
        readOk = ReadOtaInfo(&file, segmentOffset, &segment->info,
                             &segment->payloadOffset);
        if (!readOk) {
            f_close(&file);
            return false;
        }

        if ((segment->info.fileSize > totalSize) ||
                (segment->payloadOffset > totalSize -
                 segment->info.fileSize)) {
            f_close(&file);
            return false;
        }
        segment->nextOffset = segment->payloadOffset +
                              segment->info.fileSize;
        valid = ValidateSegment(segment, totalSize);
        if (!valid) {
            f_close(&file);
            return false;
        }

        printf("update segment %lu: mark=%s, payload=%lu, output=%lu\n",
               (unsigned long)(*segmentCount + 1), segment->info.mark,
               (unsigned long)segment->info.fileSize,
               (unsigned long)segment->info.originalFileSize);
        segmentOffset = segment->nextOffset;
        (*segmentCount)++;
    }

    f_close(&file);
    return (*segmentCount != 0) && (segmentOffset == totalSize);
}

static bool ReadOtaInfo(FIL *file, uint32_t segmentOffset,
                        OtaFileInfo_t *info, uint32_t *payloadOffset)
{
    FRESULT result;
    UINT bytesRead;
    uint32_t headerSize;
    uint8_t terminator;
    char *header = NULL;
    cJSON *root = NULL;
    bool success = false;
    bool seekOk;

    memset(info, 0, sizeof(*info));
    result = f_lseek(file, segmentOffset);
    seekOk = result == FR_OK;
    if (!seekOk) {
        return false;
    }

    do {
        result = f_read(file, &headerSize, sizeof(headerSize), &bytesRead);
        if ((result != FR_OK) || (bytesRead != sizeof(headerSize)) ||
                (headerSize == 0) || (headerSize > MAX_HEADER_SIZE)) {
            break;
        }

        header = malloc(headerSize + 1);
        if (header == NULL) {
            break;
        }
        result = f_read(file, header, headerSize, &bytesRead);
        if ((result != FR_OK) || (bytesRead != headerSize)) {
            break;
        }
        result = f_read(file, &terminator, sizeof(terminator), &bytesRead);
        if ((result != FR_OK) || (bytesRead != sizeof(terminator)) ||
                (terminator != 0)) {
            break;
        }

        header[headerSize] = '\0';
        root = cJSON_Parse(header);
        if (root == NULL) {
            break;
        }

        bool markOk = JsonString(root, "mark", info->mark,
                                 sizeof(info->mark));
        bool addressOk = JsonOptionalUint(root, "targetAddress",
                                          &info->targetAddress,
                                          &info->targetAddressPresent);
        bool pathOk = JsonOptionalString(root, "targetPath",
                                         info->targetPath,
                                         sizeof(info->targetPath));
        if (!markOk || !addressOk || !pathOk) {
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
        info->originalBriefCrc32 = JsonUint(root,
                                            "originalBriefCrc32");
        *payloadOffset = segmentOffset + sizeof(headerSize) +
                         headerSize + sizeof(terminator);
        success = true;
    } while (false);

    cJSON_Delete(root);
    free(header);
    return success;
}

static bool ValidateSegment(OtaSegment_t *segment, uint32_t totalSize)
{
    OtaFileInfo_t *info = &segment->info;
    bool commonValid;
    bool markMcu;
    bool markFile;

    commonValid = (info->fileSize != 0) &&
                  (info->originalFileSize != 0) &&
                  (info->encode == 1) &&
                  (info->encodeUnit != 0) &&
                  (info->encodeUnit <= DATA_UNIT_SIZE) &&
                  (info->encrypt <= 1) &&
                  (segment->payloadOffset > segment->segmentOffset) &&
                  (segment->nextOffset > segment->payloadOffset) &&
                  (segment->nextOffset <= totalSize);
    if (!commonValid) {
        return false;
    }

    markMcu = strcmp(info->mark, FILE_MARK_MCU) == 0;
    if (markMcu) {
        bool internalRange;
        bool externalRange;

        if (!info->targetAddressPresent) {
            info->targetAddress = APP_FLASH_ADDRESS;
        }
        internalRange = AddressRangeValid(info->targetAddress,
                                          info->originalFileSize,
                                          APP_FLASH_ADDRESS,
                                          INTERNAL_FLASH_END);
        externalRange = AddressRangeValid(
                            info->targetAddress, info->originalFileSize,
                            FLASH_BASE_ADDRESS,
                            FLASH_BASE_ADDRESS + FLASH_ADDR_FATFS);
        if (internalRange) {
            uint32_t offset = info->targetAddress - INTERNAL_FLASH_START;

            if ((offset % INTERNAL_FLASH_SECTOR_SIZE) != 0) {
                return false;
            }
            segment->targetType = OTA_TARGET_INNER_FLASH;
            return true;
        }
        if (externalRange) {
            uint32_t offset = info->targetAddress - FLASH_BASE_ADDRESS;

            if ((offset % FLASH_SECTOR_BYTES) != 0) {
                return false;
            }
            segment->targetType = OTA_TARGET_EXTERNAL_FLASH;
            return true;
        }
        return false;
    }

    markFile = strcmp(info->mark, FILE_MARK_FILE) == 0;
    if (markFile) {
        bool pathOk = NormalizeTargetPath(info->targetPath,
                                          sizeof(info->targetPath));
        bool updatePath;

        if (!pathOk) {
            return false;
        }
        updatePath = IsUpdateFilePath(info->targetPath);
        if (updatePath) {
            return false;
        }
        segment->targetType = OTA_TARGET_FILE;
        return true;
    }

    return false;
}

static bool ProcessPayload(const char *path, const OtaSegment_t *segment,
                           PayloadOperation_t operation)
{
    const OtaFileInfo_t *info = &segment->info;
    FIL sourceFile;
    FIL targetFile;
    FRESULT result;
    UINT bytesRead;
    uint32_t fileOffset = segment->payloadOffset;
    uint32_t fileEnd = segment->nextOffset;
    uint32_t compressedCrc = 0;
    uint32_t originalCrc = 0;
    uint32_t outputSize = 0;
    uint32_t writeAddress = info->targetAddress;
    uint32_t lastPercent = 101;
    qlz_state_decompress state = {0};
    uint8_t key[32];
    uint8_t iv[16];
    AES256_CBC_ctx aes;
    bool targetFileOpen = false;
    bool keyOk;
    bool ivOk;

    keyOk = HexToBytes(OTA_KEY_HEX, key, sizeof(key));
    ivOk = HexToBytes(OTA_IV_HEX, iv, sizeof(iv));
    if (!keyOk || !ivOk) {
        return false;
    }

    result = f_open(&sourceFile, path, FA_OPEN_EXISTING | FA_READ);
    if (result != FR_OK) {
        return false;
    }
    result = f_lseek(&sourceFile, segment->payloadOffset);
    if (result != FR_OK) {
        f_close(&sourceFile);
        return false;
    }

    if ((operation == PAYLOAD_INSTALL) &&
            (segment->targetType == OTA_TARGET_FILE)) {
        result = f_open(&targetFile, info->targetPath,
                        FA_CREATE_ALWAYS | FA_WRITE);
        if (result != FR_OK) {
            f_close(&sourceFile);
            return false;
        }
        targetFileOpen = true;
    }

    DrawProgressBarOnLcd(60, 160, 200, 9, 0,
                         _COLOR_MAKE(50, 50, 50));
    ShowProgress(0, &lastPercent);

    for (uint32_t chunkIndex = 0; fileOffset < fileEnd; chunkIndex++) {
        uint32_t firstReadSize;
        uint32_t compressedSize;
        uint32_t decompressedSize;
        uint32_t storedSize;
        uint32_t remainingSize;
        uint32_t realSize;

        firstReadSize = info->encrypt != 0 ? 16 : 9;
        if (firstReadSize > fileEnd - fileOffset) {
            printf("chunk %lu header exceeds segment\n",
                   (unsigned long)chunkIndex);
            goto failed;
        }
        result = f_read(&sourceFile, g_fileUnit, firstReadSize, &bytesRead);
        if ((result != FR_OK) || (bytesRead != firstReadSize)) {
            printf("chunk %lu header read failed\n",
                   (unsigned long)chunkIndex);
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
            printf("chunk %lu quicklz header mismatch\n",
                   (unsigned long)chunkIndex);
            goto failed;
        }

        compressedSize = qlz_size_compressed((char *)g_fileUnit);
        decompressedSize = qlz_size_decompressed((char *)g_fileUnit);
        if ((compressedSize < 9) ||
                (decompressedSize == 0) ||
                (decompressedSize > DATA_UNIT_SIZE)) {
            printf("chunk %lu invalid quicklz size\n",
                   (unsigned long)chunkIndex);
            goto failed;
        }

        if (info->encrypt != 0) {
            storedSize = ((compressedSize / 16) + 1) * 16;
        } else {
            storedSize = compressedSize;
        }
        if ((storedSize < firstReadSize) ||
                (storedSize > FILE_UNIT_SIZE)) {
            printf("chunk %lu stored size invalid\n",
                   (unsigned long)chunkIndex);
            goto failed;
        }

        remainingSize = storedSize - firstReadSize;
        if (remainingSize > fileEnd - fileOffset) {
            printf("chunk %lu payload exceeds segment\n",
                   (unsigned long)chunkIndex);
            goto failed;
        }
        if (remainingSize != 0) {
            result = f_read(&sourceFile, g_fileUnit + firstReadSize,
                            remainingSize, &bytesRead);
            if ((result != FR_OK) || (bytesRead != remainingSize)) {
                printf("chunk %lu payload read failed\n",
                       (unsigned long)chunkIndex);
                goto failed;
            }
            compressedCrc = crc32_ieee(compressedCrc,
                                       g_fileUnit + firstReadSize,
                                       bytesRead);
            fileOffset += bytesRead;
        }

        if ((info->encrypt != 0) && (remainingSize != 0)) {
            uint32_t blocks = remainingSize / 16;

            AES256_CBC_decrypt(&aes, blocks,
                               g_fileUnit + firstReadSize,
                               g_fileUnit + firstReadSize);
        }

        realSize = (uint32_t)qlz_decompress((char *)g_fileUnit,
                                            g_dataUnit, &state);
        if ((realSize != decompressedSize) ||
                (outputSize > info->originalFileSize) ||
                (realSize > info->originalFileSize - outputSize)) {
            printf("chunk %lu decompression mismatch\n",
                   (unsigned long)chunkIndex);
            goto failed;
        }
        if ((fileOffset < fileEnd) && (realSize != info->encodeUnit)) {
            printf("chunk %lu unit size mismatch\n",
                   (unsigned long)chunkIndex);
            goto failed;
        }
        originalCrc = crc32_ieee(originalCrc, g_dataUnit, realSize);

        if (operation == PAYLOAD_INSTALL) {
            bool writeOk = WriteTarget(segment, writeAddress, g_dataUnit,
                                       realSize, &targetFile);

            if (!writeOk) {
                printf("chunk %lu target write failed\n",
                       (unsigned long)chunkIndex);
                goto failed;
            }
        }
        writeAddress += realSize;
        outputSize += realSize;

        if (operation == PAYLOAD_INSTALL) {
            ShowProgress(outputSize * 100 / info->originalFileSize,
                         &lastPercent);
        } else {
            ShowProgress((fileOffset - segment->payloadOffset) * 100 /
                         info->fileSize, &lastPercent);
        }
    }

    if (targetFileOpen) {
        result = f_sync(&targetFile);
        if (result != FR_OK) {
            goto failed;
        }
        result = f_close(&targetFile);
        targetFileOpen = false;
        if (result != FR_OK) {
            f_close(&sourceFile);
            return false;
        }
    }
    f_close(&sourceFile);

    printf("segment payload crc=0x%08lx, output crc=0x%08lx\n",
           (unsigned long)compressedCrc, (unsigned long)originalCrc);
    return (outputSize == info->originalFileSize) &&
           (compressedCrc == info->crc32) &&
           (originalCrc == info->originalCrc32);

failed:
    if (targetFileOpen) {
        f_close(&targetFile);
    }
    f_close(&sourceFile);
    return false;
}

static bool TargetMatches(const OtaSegment_t *segment)
{
    const OtaFileInfo_t *info = &segment->info;
    uint32_t crc = 0;
    uint32_t offset = 0;

    if (segment->targetType == OTA_TARGET_FILE) {
        FIL file;
        FRESULT result;
        UINT bytesRead;
        uint32_t fileSize;

        result = f_open(&file, info->targetPath, FA_OPEN_EXISTING | FA_READ);
        if (result != FR_OK) {
            return false;
        }
        fileSize = (uint32_t)f_size(&file);
        if (fileSize != info->originalFileSize) {
            f_close(&file);
            return false;
        }

        while (offset < fileSize) {
            uint32_t readSize = fileSize - offset;

            if (readSize > sizeof(g_dataUnit)) {
                readSize = sizeof(g_dataUnit);
            }
            result = f_read(&file, g_dataUnit, readSize, &bytesRead);
            if ((result != FR_OK) || (bytesRead != readSize)) {
                f_close(&file);
                return false;
            }
            crc = crc32_ieee(crc, g_dataUnit, readSize);
            offset += readSize;
        }
        f_close(&file);
        return crc == info->originalCrc32;
    }

    while (offset < info->originalFileSize) {
        uint32_t readSize = info->originalFileSize - offset;

        if (readSize > sizeof(g_dataUnit)) {
            readSize = sizeof(g_dataUnit);
        }
        if (segment->targetType == OTA_TARGET_INNER_FLASH) {
            const uint8_t *data = (const uint8_t *)(info->targetAddress +
                                                    offset);

            crc = crc32_ieee(crc, data, readSize);
        } else {
            uint32_t flashOffset = info->targetAddress -
                                   FLASH_BASE_ADDRESS + offset;
            bool readOk = FlashRead(flashOffset, g_dataUnit, readSize);

            if (!readOk) {
                return false;
            }
            crc = crc32_ieee(crc, g_dataUnit, readSize);
        }
        offset += readSize;
    }

    return crc == info->originalCrc32;
}

static bool EraseTarget(const OtaSegment_t *segment)
{
    const OtaFileInfo_t *info = &segment->info;
    uint32_t sectorSize;
    uint32_t sectorCount;
    uint32_t lastPercent = 101;

    if (segment->targetType == OTA_TARGET_INNER_FLASH) {
        sectorSize = INTERNAL_FLASH_SECTOR_SIZE;
    } else if (segment->targetType == OTA_TARGET_EXTERNAL_FLASH) {
        sectorSize = FLASH_SECTOR_BYTES;
    } else {
        return false;
    }
    sectorCount = (info->originalFileSize + sectorSize - 1) / sectorSize;

    DrawProgressBarOnLcd(60, 160, 200, 9, 0,
                         _COLOR_MAKE(50, 50, 50));
    ShowProgress(0, &lastPercent);

    for (uint32_t index = 0; index < sectorCount; index++) {
        uint32_t address = info->targetAddress + index * sectorSize;
        bool eraseOk;

        if (segment->targetType == OTA_TARGET_INNER_FLASH) {
            eraseOk = InnerFlashEraseSector(address);
        } else {
            eraseOk = FlashEraseSector(address - FLASH_BASE_ADDRESS);
        }
        if (!eraseOk) {
            printf("flash erase failed at address=0x%08lx\n",
                   (unsigned long)address);
            return false;
        }
        ShowProgress((index + 1) * 100 / sectorCount, &lastPercent);
    }

    return true;
}

static bool WriteTarget(const OtaSegment_t *segment, uint32_t address,
                        const uint8_t *data, uint32_t length,
                        FIL *targetFile)
{
    if (segment->targetType == OTA_TARGET_INNER_FLASH) {
        bool addressAligned = (address % 32) == 0;

        if (!addressAligned) {
            return false;
        }
        return InnerFlashProgram(address, data, length);
    }
    if (segment->targetType == OTA_TARGET_EXTERNAL_FLASH) {
        return FlashProgram(address - FLASH_BASE_ADDRESS, data, length);
    }
    if (segment->targetType == OTA_TARGET_FILE) {
        FRESULT result;
        UINT bytesWritten;

        result = f_write(targetFile, data, length, &bytesWritten);
        return (result == FR_OK) && (bytesWritten == length);
    }
    return false;
}

static bool AddressRangeValid(uint32_t address, uint32_t length,
                              uint32_t start, uint32_t end)
{
    return (address >= start) && (address < end) &&
           (length <= end - address);
}

static bool NormalizeTargetPath(char *path, size_t pathSize)
{
    const char *relativePath = path;
    char normalized[OTA_FILE_INFO_PATH_MAX_LEN];
    const char *backslash;
    const char *parentReference;
    const char *currentReference;
    const char *duplicateSlash;
    size_t length;
    int written;
    bool hasDrive;

    hasDrive = strncmp(relativePath, "0:", 2) == 0;
    if (hasDrive) {
        relativePath += 2;
    }
    if ((relativePath[0] != '/') || (relativePath[1] == '\0')) {
        return false;
    }
    backslash = strchr(relativePath, '\\');
    parentReference = strstr(relativePath, "..");
    currentReference = strstr(relativePath, "/./");
    duplicateSlash = strstr(relativePath, "//");
    if ((backslash != NULL) || (parentReference != NULL) ||
            (currentReference != NULL) || (duplicateSlash != NULL)) {
        return false;
    }

    length = strlen(relativePath);
    if (length + 3 > sizeof(normalized)) {
        return false;
    }
    written = snprintf(normalized, sizeof(normalized), "0:%s",
                       relativePath);
    if ((written < 0) || ((size_t)written >= sizeof(normalized)) ||
            ((size_t)written >= pathSize)) {
        return false;
    }
    memcpy(path, normalized, (size_t)written + 1);
    return true;
}

static bool IsUpdateFilePath(const char *path)
{
    const char *name = path;
    bool hasDrive;

    hasDrive = strncmp(name, "0:", 2) == 0;
    if (hasDrive) {
        name += 2;
    }
    if (*name == '/') {
        name++;
    }
    return StringEqualIgnoreCase(name, "update.bin");
}

static bool StringEqualIgnoreCase(const char *first, const char *second)
{
    while ((*first != '\0') && (*second != '\0')) {
        char firstChar = *first;
        char secondChar = *second;

        if ((firstChar >= 'A') && (firstChar <= 'Z')) {
            firstChar = (char)(firstChar - 'A' + 'a');
        }
        if ((secondChar >= 'A') && (secondChar <= 'Z')) {
            secondChar = (char)(secondChar - 'A' + 'a');
        }
        if (firstChar != secondChar) {
            return false;
        }
        first++;
        second++;
    }
    return (*first == '\0') && (*second == '\0');
}

static void ShowStage(const char *stage, uint32_t segmentNumber)
{
    char text[32];

    snprintf(text, sizeof(text), "%s %lu#", stage,
             (unsigned long)segmentNumber);
    LcdClearArea(60, 120, 260, 200, 0);
    DrawStringOnLcd(105, 120, text, _COLOR_MAKE(255, 255, 255),
                    &lv_font_montserrat_14);
}

static void ShowFailure(const char *message)
{
    LcdClearArea(60, 120, 260, 200, 0);
    DrawStringOnLcd(110, 120, message, _COLOR_MAKE(255, 0, 0),
                    &lv_font_montserrat_14);
}

static void ShowProgress(uint32_t percent, uint32_t *lastPercent)
{
    char percentText[16];

    if (percent == *lastPercent) {
        return;
    }
    snprintf(percentText, sizeof(percentText), "%lu%%",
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

    if ((item == NULL) || (item->type != cJSON_Number) ||
            (item->valuedouble < 0) ||
            (item->valuedouble > 4294967295.0)) {
        return 0;
    }
    return (uint32_t)item->valuedouble;
}

static bool JsonOptionalUint(const cJSON *root, const char *name,
                             uint32_t *value, bool *present)
{
    const cJSON *item = cJSON_GetObjectItem((cJSON *)root, name);

    *value = 0;
    *present = false;
    if (item == NULL) {
        return true;
    }
    if ((item->type != cJSON_Number) || (item->valuedouble < 0) ||
            (item->valuedouble > 4294967295.0)) {
        return false;
    }
    *value = (uint32_t)item->valuedouble;
    *present = true;
    return true;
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

static bool JsonOptionalString(const cJSON *root, const char *name,
                               char *value, size_t valueSize)
{
    const cJSON *item = cJSON_GetObjectItem((cJSON *)root, name);

    value[0] = '\0';
    if (item == NULL) {
        return true;
    }
    return JsonString(root, name, value, valueSize);
}

static void DeleteUpdate(const char *path)
{
    FRESULT result = f_unlink(path);

    printf("delete %s, result=%u\n", path, (unsigned int)result);
}
