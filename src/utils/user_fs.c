#include "user_fs.h"

#include <stdio.h>

static FATFS g_flashFileSystem;

void FsMount(void)
{
    FRESULT result = f_mount(&g_flashFileSystem, "0:", 1U);

    if (result != FR_OK) {
        printf("filesystem mount failed, error=%u\n",
               (unsigned int)result);
    }
}

void FatfsError(FRESULT error)
{
    printf("fatfs error=%u\n", (unsigned int)error);
}
