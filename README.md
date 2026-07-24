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

## Update package

`update.bin` may contain up to eight OTA segments concatenated without padding.
The bootloader parses each segment from its JSON header and verifies every
segment before modifying any target. Installation progress is shown separately
for each segment.

- `~update!` writes to the JSON `targetAddress`. Internal application Flash and
  external NOR before the FatFs partition are supported. Legacy packages with
  no address default to `0x08020000`.
- `~file!` writes the decompressed data to JSON `targetPath` on FatFs volume
  `0:`. The destination directory must already exist.
- A target whose size and CRC32 already match `originalFileSize` and
  `originalCrc32` is skipped. This also lets an interrupted multi-segment update
  continue without rewriting completed segments.

## Build

```bat
.\build.bat
.\build.bat rebuild
.\build.bat flash
```

`flash` programs only the bootloader image with J-Link.

## Flash layout status

The bootloader and prism_h7 application both use `0x08020000` as the default
application address. Internal update targets are restricted to the application
region so an OTA package cannot overwrite the bootloader.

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
