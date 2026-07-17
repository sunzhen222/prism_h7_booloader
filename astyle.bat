@echo off
pushd tools
astyle -A3nUpHcQ ..\src\core\*.c ..\src\core\*.h ^
    ..\src\driver\drv_gpio.c ..\src\driver\drv_uart.c ^
    ..\src\driver\drv_fmc.c ..\src\driver\drv_lcd.c ^
    ..\src\driver\drv_i2c.c ..\src\driver\drv_touch.c ^
    ..\src\driver\drv_qspi.c ..\src\driver\drv_flash.c ^
    ..\src\driver\drv_inner_flash.c ..\src\driver\drv_inner_flash.h ^
    ..\src\utils\user_assert.c ..\src\utils\user_delay.c ^
    ..\src\utils\user_memory.c ..\src\utils\user_fs.c ^
    ..\src\application\check_app.c ..\src\application\check_app.h ^
    ..\src\application\recovery_mode.c ..\src\application\recovery_mode.h ^
    ..\src\application\draw_on_lcd.c ..\src\application\draw_on_lcd.h ^
    ..\src\bootloader\*.c ..\src\bootloader\*.h ^
    ..\src\components\reduced_gl\*.c ..\src\components\reduced_gl\*.h
popd
