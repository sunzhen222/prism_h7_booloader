#include "recovery_mode.h"

#include <stdio.h>

#include "check_app.h"
#include "drv_flash.h"
#include "drv_i2c.h"
#include "drv_lcd.h"
#include "ff.h"
#include "reduced_gl.h"
#include "usb_device.h"
#include "user_fs.h"

#define BOOTLOADER_VERSION "v0.1.0"
#define UPDATE_FILE_PATH "0:update.bin"

static void ShowMainMenu(void);
static void RebootCallback(void);
static void WipeCallback(void);
static void CheckUpdateFile(void);

static volatile bool g_refreshFileStatus;
static bool g_updateFileAvailable;
static WidgetLabel_t *g_wipeStatus;

void RecoveryMode(void)
{
    printf("enter recovery mode\n");

    FlashInit();
    printf("recovery: flash ready\n");
    FsMount();
    printf("recovery: filesystem checked\n");
    I2cInit();
    printf("recovery: i2c ready\n");
    LcdInit();
    printf("recovery: lcd ready\n");
    ReducedGlInit();
    printf("recovery: touch ready\n");
    CheckUpdateFile();
    ShowMainMenu();
    MX_USB_DEVICE_Init();
    printf("recovery: usb ready\n");

    for (;;) {
        ReducedGlHandler();
        if (g_refreshFileStatus) {
            g_refreshFileStatus = false;
            FsMount();
            CheckUpdateFile();
            if (g_updateFileAvailable) {
                printf("recovery: update.bin ready, rebooting to install\n");
                HAL_Delay(20U);
                NVIC_SystemReset();
            }
            ShowMainMenu();
        }
    }
}

void RefreshFileStatus(void)
{
    g_refreshFileStatus = true;
}

static void ShowMainMenu(void)
{
    DeleteAllWidgets();
    g_wipeStatus = NULL;
    CreateLabel(92U, 22U, _COLOR_MAKE(255U, 255U, 255U),
                "Recovery Mode");
    CreateLabel(137U, 48U, _COLOR_MAKE(255U, 255U, 255U),
                BOOTLOADER_VERSION);

    CreateButton(60U, 95U, 200U, 44U,
                 _COLOR_MAKE(0U, 70U, 220U),
                 _COLOR_MAKE(0U, 35U, 130U),
                 "Reboot", RebootCallback);
    CreateButton(60U, 155U, 200U, 44U,
                 _COLOR_MAKE(80U, 80U, 80U),
                 _COLOR_MAKE(45U, 45U, 45U),
                 "Wipe Device", WipeCallback);

    if (!CheckApp()) {
        CreateLabel(128U, 230U, _COLOR_MAKE(255U, 160U, 0U), "NO APP");
    }
    if (g_updateFileAvailable) {
        CreateLabel(22U, 270U, _COLOR_MAKE(0U, 255U, 0U),
                    "update.bin is ready");
        CreateLabel(36U, 292U, _COLOR_MAKE(0U, 255U, 0U),
                    "reboot to install");
    } else {
        CreateLabel(24U, 270U, _COLOR_MAKE(190U, 190U, 190U),
                    "copy update.bin by USB");
    }
}

static void RebootCallback(void)
{
    printf("recovery: reboot button pressed\n");
    HAL_Delay(20U);
    NVIC_SystemReset();
}

static void WipeCallback(void)
{
    if (g_wipeStatus == NULL) {
        g_wipeStatus = CreateLabel(76U, 220U,
                                   _COLOR_MAKE(255U, 180U, 0U),
                                   "Not supported yet");
    }
}

static void CheckUpdateFile(void)
{
    FIL file;
    FRESULT result;

    g_updateFileAvailable = false;
    result = f_open(&file, UPDATE_FILE_PATH, FA_OPEN_EXISTING | FA_READ);
    if (result == FR_OK) {
        g_updateFileAvailable = f_size(&file) > 0U;
        (void)f_close(&file);
    }
}
