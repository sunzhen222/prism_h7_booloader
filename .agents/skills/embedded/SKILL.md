---
name: embedded
description: prism_h7 Bootloader 工程专用的 STM32H723 裸机开发技能。用于在本工程中执行 CMake/Ninja/Arm GCC 编译、J-Link 烧录、内部与外部 Flash 布局调整、加密 update.bin 升级、PF5 Recovery、USB MSC/FatFs、APP 校验跳转、cm_backtrace 故障定位和底层驱动修改。
---

# prism_h7 Bootloader 嵌入式开发

## 工程定位

- 将工程根目录视为 `F:\work\prism_h7\code\prism_h7_booloader`。
- 目标芯片为 STM32H723ZG/STM32H723ZGT6，工程为裸机程序，不使用 RTOS。
- 使用 CMake、Ninja 和 Arm GNU Toolchain 构建；以根目录 `CMakeLists.txt` 中显式列出的源文件为准。不要因为文件存在于 `src` 中就假定它会参与编译。
- 硬件驱动、CubeMX 配置、网表和芯片资料优先参考同级主工程 `F:\work\prism_h7\code\prism_h7`。
- Bootloader 与 Recovery 的上层交互可参考 `F:\work\cipher_node_touch\code\cipher_node_touch_bootloader`，但驱动、HAL、USB 和芯片行为必须以 prism_h7 与 STM32H723 为准，不要照搬 STM32F4 假设。
- 遇到内部 Flash 最终分区、升级协议变更、密钥变更、全片擦除或其他重大且不可逆的问题，停止修改并向用户确认，不要自行猜测。

## 标准工作流

在工程根目录执行：

```powershell
.\build.bat
.\build.bat rebuild
.\build.bat flash
.\build.bat rebuild flash
.\astyle.bat
```

- 日常增量编译使用 `.\build.bat`，交付前至少执行一次 `.\build.bat rebuild`。
- 修改 C/C++ 文件后执行 `.\astyle.bat`，再重新编译。
- `flash` 会通过 J-Link/SWD 写入 Bootloader 镜像。除非用户明确要求，不要烧录、整片擦除或覆盖设备上的 APP/数据。
- 主要产物位于 `build`：`prism_h7_bootloader.elf`、`.bin`、`.hex`、`.map` 和 `compile_commands.json`。
- 编译后检查链接器内存统计与 `.bin` 大小。Bootloader 目前约占一个 128 KiB sector，但每次涉及功能、字体、文件系统或调试库变化后都必须重新测量，不要依赖固定历史数值。
- J-Link 配置使用 STM32H723ZG。烧录失败时先核对探针、VTref、SWD 连接和目标供电，并报告证据，不要凭猜测修改时钟或芯片型号。

## 启动与 Recovery 流程

保持以下启动顺序：

1. 复位后检测 PF5 低电平；连续按住 1 秒进入 Recovery。
2. 未进入 Recovery 时挂载外部 NOR Flash 上的 FatFs，检查并安装有效的 `0:update.bin`。
3. 校验 APP 向量表；有效则清理 Bootloader 状态并跳转 APP。
4. APP 无效或升级无法继续时进入 Recovery。

- PF5 是已确认的 Recovery 按键，不要擅自改脚或改变“连续按住 1 秒”的语义。
- Recovery 使用 USB MSC 暴露 FatFs 分区。
- 保留 Wipe Device 按钮，但必须保持非破坏性：点击后只提示暂不支持，不得擦除数据。
- 修改 UI 或状态机时确保升级、错误提示和 USB 文件访问仍由主循环推进，不要在中断中执行耗时操作。

## 内部 Flash 与 APP 跳转

- STM32H723 内部 Flash 为 1 MiB，共 8 个 128 KiB sector。
- 当前 `src/core/flash_layout.h` 中 `APP_FLASH_ADDRESS` 暂为 `0x08020000`；这是临时边界，不代表最终分区已经确认。
- 当前 Bootloader 链接脚本 `src/STM32H723ZGTx_FLASH.ld` 仍可能覆盖完整 Flash 范围。修改最终分区前必须取得用户确认。
- 分区调整必须同步核对：
  - Bootloader 链接脚本的 FLASH ORIGIN/LENGTH；
  - `APP_FLASH_ADDRESS`；
  - APP 链接地址和 VTOR；
  - OTA 打包地址、允许的 APP 最大长度；
  - 擦除 sector 计算、写入边界与 APP 有效性校验。
- 在 APP 尚未迁移到最终起始地址时，不要把 Bootloader 与现有从 `0x08000000` 启动的 APP 作为可共同部署版本交付。
- 跳转 APP 前校验 MSP 位于有效 H7 SRAM，Reset_Handler 为 Thumb 地址且落在允许的 APP Flash 范围。
- 跳转前反初始化外设/时钟和 HAL，关闭并清除中断，设置 VTOR、MSP 与 CONTROL，再调用 APP 入口。
- Flash 写入遵循 H7 flash-word 32 字节粒度；先完整验证升级包，再擦除和写入，所有边界计算都需防止覆盖 Bootloader。

## 外部 Flash、FatFs 与 OTA

- 外部 NOR Flash 总容量为 16 MiB，以 `src/core/flash_map.h` 和驱动定义为准。
- 当前布局为：前 8 MiB 代码/升级区域；FatFs 从 `0x00800000` 开始，大小为 2000 × 4096 字节；随后为设备设置与错误信息区域，各 4 KiB。
- Recovery MSC 与 MCU 端 FatFs 访问同一分区。修改扇区大小、偏移或容量时同步检查 USB MSC、diskio 和 Flash 擦写边界。
- FatFs 保持单卷、可写、非重入配置。当前代码页为 437，长文件名关闭。
- 不要把 `ffunicode.c` 或日文字库表重新加入链接；它会显著增大 Flash 占用。若确需 Unicode/日文支持，先报告尺寸变化并向用户确认。
- `update.bin` 使用工程既有的 JSON 头、AES-256-CBC、QuickLZ 与 CRC 流程，并与主工程打包器及密钥保持一致。
- `tools/ota_file_maker/key.json` 属于敏感配置，不要输出、复制到日志、提交或擅自修改。
- OTA 测试包必须按最终 APP 链接地址构建；在分区未确认前，只做不会导致错误部署的验证。

## USB MSC 约束

- Recovery 是单一 USB MSC 设备，不是复合设备或 CDC 设备。
- `MSC_MEDIA_PACKET` 保持为 4096 字节，并与存储层/FatFs 块大小一致。
- STM32H7 USB 库的 `USBD_MSC_RegisterStorage` 在非复合设备下必须直接设置 `pdev->pUserData[0] = fops`；只有复合设备路径才允许按已校验的 classId 取槽位。
- 不要恢复无条件 `classId--` 的实现。该错误会造成 `pUserData` 越界，并可能以随机 PC 的 BusFault 表现。
- 保留 `usb_device.c` 对 `pUserData[0] == &USBD_Storage_Interface_fops_HS` 的检查；修改 USB 初始化后重点验证该断言和枚举过程。

## 裸机与中断规则

- 不要引入 FreeRTOS/CMSIS-RTOS 依赖，除非用户明确要求架构变更。
- ISR 中只做清标志、采样或设置待处理标记；禁止在 ISR 中执行阻塞 HAL、I2C、Flash、USB、文件系统、延时或格式化打印。
- 触摸 EXTI 保持只设置 `g_touchPending`，由主循环调用 `TouchProcess`。
- 新增长流程时设计为主循环可推进的状态机，避免阻塞 Recovery 的 USB 与界面响应。

## cm_backtrace 与故障定位

- cm_backtrace 使用 bare-metal 模式，并在 USART1 可用后初始化。
- 调试串口为 USART1，PB14/PB15，921600 8N1。
- 保留 Release 构建中的 `-g3`，调试信息只进入 ELF，不会直接增加 BIN 的装载体积。
- 解析地址时必须使用产生故障固件对应的 ELF：

```powershell
arm-none-eabi-addr2line -e build\prism_h7_bootloader.elf -a -f -C <address...>
```

- 同时检查 `.map`、`arm-none-eabi-nm`、`arm-none-eabi-objdump`、SCB Fault 寄存器和复位原因；不要只根据一条 PC 猜结论。
- 随机或非 Flash/SRAM 的 PC 优先排查函数指针、对象/回调表越界、栈破坏及 USB `pUserData`/classId 使用。
- Fault/assert 路径应输出寄存器和调用栈后停住，避免立即复位冲掉证据。
- 使用 `diagnose.jlink` 时低速连接、暂停 CPU，并读取 RCC RSR 与 SCB Fault 寄存器；记录原始值后再解释。

## 验证清单

- 完整重建成功，检查 ELF/BIN/HEX/MAP 及链接器内存统计。
- 确认未意外链接 `ffunicode`、RTOS、USB CDC 或未使用的 APP 模块。
- 检查 APP 写入、擦除和向量校验不会越过已确认的分区边界。
- 对链接地址、函数指针或 Fault 修复，使用 map/nm/objdump 和匹配 ELF 形成证据链。
- 有硬件条件时验证：
  - Flash 清空或 APP 无效时进入 Recovery；
  - PF5 连续按住 1 秒进入 Recovery；
  - USB MSC 正常枚举并可访问文件系统；
  - 放入有效 `update.bin` 后状态提示和升级流程正确；
  - Wipe Device 只显示“暂不支持”，不修改 Flash。
- 交付时说明编译结果、当前 BIN 大小、已执行的硬件验证，以及仍依赖最终 APP 分区确认的事项。

## 代码风格

- 使用 `.\astyle.bat` 统一 K&R 风格，不手工制造大范围无关格式变化。
- 公共函数使用 CamelCase，局部变量使用 camelCase，全局变量使用 `g_` 前缀，类型使用 `_t` 后缀。
- 日志和注释优先使用清晰英文；避免在关键启动路径加入大量动态分配或不可控格式化输出。
- 保留用户已有修改，避免改动与任务无关的源文件和生成文件。
