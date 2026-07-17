# prism_h7 bootloader

STM32H723ZG bootloader with encrypted `update.bin` installation and a built-in
USB mass-storage recovery mode.

## Current boot flow

1. Hold the board `KEY` button (`PF5`, active low) continuously for one second
   after reset to enter Recovery Mode.
2. Otherwise mount the existing external-flash FatFs partition and install a
   valid `0:update.bin`.
3. Validate the application vector table and jump to the application.
4. Enter Recovery Mode if the application vector is invalid.

Recovery exposes the FatFs partition over USB MSC. The **Wipe Device** button
is intentionally non-destructive and only displays `Not supported yet`.

## Build

```bat
.\build.bat
.\build.bat rebuild
.\build.bat flash
```

`flash` programs only the bootloader image with J-Link.

## Flash layout status

The application address in `src/core/flash_layout.h` is provisional. The
prism_h7 application project has not been relocated. Do not deploy the
bootloader and application together until the final internal-Flash partition
has been approved and both projects use the same application address.

FatFs uses OEM code page 437 with long-file-name support disabled. The large
Japanese conversion table (`ffunicode.c`) is not linked.

## Fault diagnostics

USART1 uses 921600 baud, 8 data bits, no parity and one stop bit. At boot it
prints the RCC reset flags and each Recovery initialization stage.

CmBacktrace handles HardFault, MemManage, BusFault and UsageFault. A fault or
assertion prints registers and a call stack, then stops instead of resetting.
Resolve reported addresses with the matching ELF file, for example:

```bat
arm-none-eabi-addr2line -a -f -C -e build\prism_h7_bootloader.elf 0x08001234
```

`diagnose.jlink` can halt an attached target and read RCC/SCB fault registers.
