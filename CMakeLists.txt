cmake_minimum_required(VERSION 3.22)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_PROJECT_NAME prism_h7_bootloader)
if(NOT CMAKE_TOOLCHAIN_FILE)
    include(cmake/gcc-arm-none-eabi.cmake)
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
project(${CMAKE_PROJECT_NAME} LANGUAGES C ASM)

set(SRC ${CMAKE_SOURCE_DIR}/src)
set(CORE ${SRC}/core)
set(DRIVER ${SRC}/driver)
set(UTILS ${SRC}/utils)
set(FATFS ${SRC}/fatfs)
set(APP ${SRC}/application)
set(BOOT ${SRC}/bootloader)
set(COMP ${SRC}/components)
set(CM_BACKTRACE ${SRC}/cm_backtrace)
set(ST ${SRC}/st_libs)
set(HAL ${ST}/STM32H7xx_HAL_Driver)
set(CMSIS ${ST}/CMSIS)
set(USB ${SRC}/usb_device)

set(OTA_KEY_FILE ${CMAKE_SOURCE_DIR}/tools/ota_file_maker/key.json)
file(READ ${OTA_KEY_FILE} OTA_KEY_JSON)
string(JSON OTA_KEY_HEX GET "${OTA_KEY_JSON}" keyHex)
string(JSON OTA_IV_HEX GET "${OTA_KEY_JSON}" ivHex)
string(LENGTH "${OTA_KEY_HEX}" OTA_KEY_HEX_LENGTH)
string(LENGTH "${OTA_IV_HEX}" OTA_IV_HEX_LENGTH)
if(NOT OTA_KEY_HEX_LENGTH EQUAL 64 OR
        NOT OTA_KEY_HEX MATCHES "^[0-9A-Fa-f]+$")
    message(FATAL_ERROR "Invalid AES-256 key in ${OTA_KEY_FILE}")
endif()
if(NOT OTA_IV_HEX_LENGTH EQUAL 32 OR
        NOT OTA_IV_HEX MATCHES "^[0-9A-Fa-f]+$")
    message(FATAL_ERROR "Invalid AES-CBC IV in ${OTA_KEY_FILE}")
endif()
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/generated)
configure_file(
    ${BOOT}/ota_key.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/ota_key.h
    @ONLY
)

set(SOURCES
    ${CORE}/main.c
    ${CORE}/boot_system.c
    ${CORE}/software_version.c
    ${CORE}/system_stm32h7xx.c
    ${CORE}/syscalls.c
    ${CORE}/sysmem.c
    ${CORE}/stm32h7xx_it.c
    ${CORE}/stm32h7xx_hal_timebase_tim.c
    ${DRIVER}/drv_gpio.c
    ${DRIVER}/drv_uart.c
    ${DRIVER}/drv_fmc.c
    ${DRIVER}/drv_lcd.c
    ${DRIVER}/drv_i2c.c
    ${DRIVER}/drv_touch.c
    ${DRIVER}/drv_qspi.c
    ${DRIVER}/drv_flash.c
    ${DRIVER}/drv_inner_flash.c
    ${UTILS}/user_assert.c
    ${UTILS}/user_delay.c
    ${UTILS}/user_memory.c
    ${UTILS}/user_utils.c
    ${UTILS}/user_fs.c
    ${FATFS}/ff.c
    ${FATFS}/diskio.c
    ${APP}/lv_font.c
    ${APP}/lv_font_fmt_txt.c
    ${APP}/lv_utils.c
    ${APP}/lv_font_montserrat_14.c
    ${APP}/draw_on_lcd.c
    ${APP}/check_app.c
    ${APP}/recovery_mode.c
    ${COMP}/reduced_gl/reduced_gl.c
    ${COMP}/checksum/crc.c
    ${COMP}/quicklz/quicklz.c
    ${COMP}/cjson/cJSON.c
    ${CM_BACKTRACE}/cm_backtrace.c
    ${CM_BACKTRACE}/fault_handler/gcc/cmb_fault.S
    ${BOOT}/firmware_update.c
    ${CMAKE_SOURCE_DIR}/third/ctaes/ctaes.c
    ${USB}/App/usb_device.c
    ${USB}/App/usbd_desc.c
    ${USB}/App/usbd_storage_if.c
    ${USB}/Target/usbd_conf.c
    ${USB}/STM32_USB_Device_Library/Core/Src/usbd_core.c
    ${USB}/STM32_USB_Device_Library/Core/Src/usbd_ctlreq.c
    ${USB}/STM32_USB_Device_Library/Core/Src/usbd_ioreq.c
    ${USB}/STM32_USB_Device_Library/Class/MSC/Src/usbd_msc.c
    ${USB}/STM32_USB_Device_Library/Class/MSC/Src/usbd_msc_bot.c
    ${USB}/STM32_USB_Device_Library/Class/MSC/Src/usbd_msc_data.c
    ${USB}/STM32_USB_Device_Library/Class/MSC/Src/usbd_msc_scsi.c
    ${HAL}/Src/stm32h7xx_hal.c
    ${HAL}/Src/stm32h7xx_hal_cortex.c
    ${HAL}/Src/stm32h7xx_hal_dma.c
    ${HAL}/Src/stm32h7xx_hal_dma_ex.c
    ${HAL}/Src/stm32h7xx_hal_exti.c
    ${HAL}/Src/stm32h7xx_hal_flash.c
    ${HAL}/Src/stm32h7xx_hal_flash_ex.c
    ${HAL}/Src/stm32h7xx_hal_gpio.c
    ${HAL}/Src/stm32h7xx_hal_i2c.c
    ${HAL}/Src/stm32h7xx_hal_i2c_ex.c
    ${HAL}/Src/stm32h7xx_hal_mdma.c
    ${HAL}/Src/stm32h7xx_hal_ospi.c
    ${HAL}/Src/stm32h7xx_hal_pcd.c
    ${HAL}/Src/stm32h7xx_hal_pcd_ex.c
    ${HAL}/Src/stm32h7xx_hal_pwr.c
    ${HAL}/Src/stm32h7xx_hal_pwr_ex.c
    ${HAL}/Src/stm32h7xx_hal_rcc.c
    ${HAL}/Src/stm32h7xx_hal_rcc_ex.c
    ${HAL}/Src/stm32h7xx_hal_sram.c
    ${HAL}/Src/stm32h7xx_hal_tim.c
    ${HAL}/Src/stm32h7xx_hal_tim_ex.c
    ${HAL}/Src/stm32h7xx_hal_uart.c
    ${HAL}/Src/stm32h7xx_hal_uart_ex.c
    ${HAL}/Src/stm32h7xx_ll_fmc.c
    ${HAL}/Src/stm32h7xx_ll_usb.c
    ${SRC}/startup_stm32h723xx.s
)

add_executable(${PROJECT_NAME} ${SOURCES})

target_compile_definitions(${PROJECT_NAME} PRIVATE
    USE_HAL_DRIVER
    STM32H723xx
    REDUCED_GL_PIXEL_FORMAT=REDUCED_GL_PIXEL_FORMAT_RGB565
)

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/generated
    ${CORE} ${DRIVER} ${UTILS} ${FATFS} ${APP} ${BOOT}
    ${CM_BACKTRACE}
    ${COMP}/checksum ${COMP}/quicklz ${COMP}/cjson ${COMP}/reduced_gl
    ${CMAKE_SOURCE_DIR}/third/ctaes
    ${USB}/App ${USB}/Target
    ${USB}/STM32_USB_Device_Library/Core/Inc
    ${USB}/STM32_USB_Device_Library/Class
    ${USB}/STM32_USB_Device_Library/Class/MSC/Inc
    ${HAL}/Inc ${HAL}/Inc/Legacy
    ${CMSIS}/Device/ST/STM32H7xx/Include ${CMSIS}/Include
)

set(HEX_FILE ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.hex)
set(BIN_FILE ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.bin)
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} --gap-fill=0xFF -O ihex $<TARGET_FILE:${PROJECT_NAME}> ${HEX_FILE}
    COMMAND ${CMAKE_OBJCOPY} --gap-fill=0xFF -O binary $<TARGET_FILE:${PROJECT_NAME}> ${BIN_FILE}
    COMMAND ${CMAKE_SIZE} --format=berkeley $<TARGET_FILE:${PROJECT_NAME}>
    BYPRODUCTS ${HEX_FILE} ${BIN_FILE}
    COMMENT "Generating ${PROJECT_NAME}.hex and ${PROJECT_NAME}.bin"
    VERBATIM
)
