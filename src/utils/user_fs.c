#include "user_fs.h"

#include <stdio.h>

static FATFS g_flashFileSystem;

void FsMount(void)
{
    const MKFS_PARM formatOptions = {
        .fmt = FM_ANY | FM_SFD,
        .n_fat = 0,
        .align = 0,
        .n_root = 0,
        .au_size = 0,
    };
    FRESULT result;

    result = f_mount(&g_flashFileSystem, "0:", 1);
    if (result == FR_NO_FILESYSTEM) {
        printf("filesystem not found, formatting\n");
        result = f_mkfs("0:", &formatOptions, g_flashFileSystem.win, sizeof(g_flashFileSystem.win));
        if (result != FR_OK) {
            printf("filesystem format failed, error=%u\n", (unsigned int)result);
            return;
        }

        result = f_mount(&g_flashFileSystem, "0:", 1);
        if (result == FR_OK) {
            printf("filesystem formatted and mounted\n");
        }
    }

    if (result != FR_OK) {
        printf("filesystem mount failed, error=%u\n",
               (unsigned int)result);
    }
}

void FatfsError(FRESULT error)
{
    printf("fatfs error=%u\n", (unsigned int)error);
}
