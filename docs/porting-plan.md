# OpenDUNE → ESP32-S3 移植方案

> 状态：M0 已完成（2026-11-25），固件可编译、链接。文中带「M0 实测」的地方是落地时修正过的结论。
> 上游引擎：[OpenDUNE/OpenDUNE](https://github.com/OpenDUNE/OpenDUNE)（GPLv2，参考提交 `ebea79a`）
> 环境与硬件参考：[easymcucourse/tiny386hen](https://github.com/easymcucourse/tiny386hen)（参考提交 `79008d7`）

## 1. 目标

在与 tiny386hen 相同的 ESP32-S3 开发板上原生运行 OpenDUNE（Dune II 引擎的 C 语言重写版）。这是原生编译，不经过 x86 模拟。

- 画面：320×200 8bpp 调色板，显示在 320×240 的 ILI9341 屏上，上下各留 20 像素黑边
- 输入：USB HID 鼠标和键盘（复用 tiny386hen 的 `usb_input.c`）
- 音效：Dune II 的 8bit PCM（VOC）经 I2S 输出
- 音乐：分阶段实现，第一版静音
- 数据：Dune II 1.07 DOS 版的 PAK 数据文件放在 SD 卡上（**用户自备，不随固件分发**）
- 存档：写到 SD 卡

## 2. 为什么可行

| 项目 | 结论 |
|---|---|
| CPU | 上游已支持 Atari ST：8MHz 68000 能跑 6–15fps，68030 能跑满 60fps。S3 的 240MHz 双核 LX7 绰绰有余。 |
| 内存 | 4 块屏幕缓冲约 256KB，`gui.c` 中的 64000 字节静态 WSA 缓冲，地图数组约 24KB，再加精灵、图标、语音等运行时加载数据。原版 DOS 游戏在 640KB 加 EMS 下运行，Atari 机器最多 4MB，所以 8MB PSRAM 足够。 |
| 平台抽象 | 视频只有 8 个接口（`src/video/video.h`），音效 5 个（`dsp.h`），MIDI 5 个（`midi.h`），另有线程/信号量（`os/thread.h`）和定时器（`timer.c`）。 |
| 字节序 | ESP32-S3 是小端，与 x86 一致，PAK 文件和存档读写无需改动。 |
| 局部刷新 | 引擎默认维护脏矩形（`GFX_Screen_GetDirtyArea`）。逐行脏块位图 `g_dirty_blocks[200]`（每行 32 个 10 像素宽的块）上游只给 Atari 打开；M0 实测：在编译时定义 `GFX_STORE_DIRTY_AREA_BLOCKS` 即可启用，不用改源码。 |

## 3. 硬件基线（沿用 tiny386hen `board_ili9341.h`）

| 外设 | 配置 |
|---|---|
| 模组 | ESP32-S3，16MB Flash（DIO 80M），8MB Octal PSRAM（80M）。M0 实测：tiny386hen 的 120M 配置依赖 `CONFIG_IDF_EXPERIMENTAL_FEATURES`，否则编译报 "FLASH and PSRAM Mode configuration are not supported"；本项目用 80M，性能足够 |
| LCD | ILI9341 SPI，SPI2_HOST，60MHz；CS=14 RST=13 DC=12 MOSI=11 SCLK=10；横屏需要 `swap_xy` 和 `mirror(true,true)` |
| SD | SDMMC 4-bit：D0=5 D1=4 D2=16 D3=15 CLK=7 CMD=6，FAT32 挂载在 `/sdcard` |
| I2S | BCLK=41 WS=42 DOUT=40，MCLK 不使用 |
| USB | OTG Host，接 HID 鼠标和键盘，支持 Hub |

引脚集中放在 `board_ili9341.h`，换板时只需改这一个头文件。后续可以照 tiny386hen 的做法改用 ini 配置。

## 4. 开发环境（与 tiny386hen 一致）

- ESP-IDF **v5.5.1**，本机已安装在 `C:\Espressif\frameworks\esp-idf-v5.5.1`
- 在 PowerShell 中先激活环境。M0 实测：本机直接运行 `export.ps1` 会去找 Python 3.12 的虚拟环境而失败；安装器实际装的是 `idf5.5_py3.11_env`，所以要用安装器自带的初始化脚本：

```powershell
. C:\Espressif\Initialize-Idf.ps1
```

- 构建和烧录：提供 `script/build-ili9341.ps1` 和 `.sh` 两个版本，结构照搬 tiny386hen：`idf.py build` 之后用 esptool `merge_bin` 生成 `release/esp/flash_image_ILI9341.bin`
- 组件依赖（`idf_component.yml`）：`espressif/esp_lcd_ili9341 ^1`、`espressif/usb_host_hid ^1.0.0`

### sdkconfig 关键项（取自 `sdkconfig.ili9341`，按本项目调整）

```
CONFIG_IDF_TARGET="esp32s3"
CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y
CONFIG_ESPTOOLPY_FLASHFREQ_80M=y
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"
CONFIG_COMPILER_OPTIMIZATION_PERF=y
CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240=y
CONFIG_SPIRAM=y
CONFIG_SPIRAM_MODE_OCT=y
CONFIG_SPIRAM_SPEED_80M=y
CONFIG_SPIRAM_USE_MALLOC=y
CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=16384
CONFIG_SPIRAM_MALLOC_RESERVE_INTERNAL=32768
CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=y   # 大静态数组放到 PSRAM
CONFIG_SPIRAM_XIP_FROM_PSRAM=y
CONFIG_FREERTOS_HZ=1000                          # 定时器精度需要 1ms
CONFIG_FATFS_LFN_HEAP=y
CONFIG_ESP_MAIN_TASK_STACK_SIZE=8192
```

本项目不需要 tiny386hen 的 JIT、超频（260MHz）和 IRAM 段等调优，第一版全部去掉。

### 分区表（草案）

```
# Name,     Type, SubType, Offset,   Size
nvs,        data, nvs,     0x9000,   24K
phy_init,   data, phy,     0xf000,   4K
factory,    app,  factory, 0x10000,  3M
ini,        data, undefined, ,       64K
```

游戏数据和存档都放在 SD 卡，不占 Flash。

## 5. 仓库结构

```
OpenDUNE4ESP32S3/
├── refs/opendune/            # git submodule → OpenDUNE/OpenDUNE（上游源码，不改动）
├── src/esp/
│   ├── components/opendune/  # 引擎组件（编译出 libopendune.a）
│   │   ├── CMakeLists.txt    # 上游源文件清单、生成 rev.c、编译宏
│   │   ├── linker.lf         # 把引擎的 .bss 整体放进 PSRAM
│   │   ├── overlay/          # 上游文件的修改副本：timer.c（ESP_PLATFORM 分支）、driver.c（加载 .ADL）
│   │   ├── third_party/      # AdPlug adl.cpp（ADL 播放器）、fmopl（OPL2 模拟）
│   │   └── port/             # video_esp.c、dsp_esp.c、mpu_adl.c、adl_music.cpp、
│   │                         # opendune_port.h（引擎与板级的接口）、port_hooks.c（弱符号默认实现）
│   └── main/                 # esp_main.c、storage.c、board_ili9341.h
│                             # M1 以后加入：lcd_ili9341.c、i2s.c、usb_input.c（移植自 tiny386hen）
├── make/esp-ili9341/         # ESP-IDF 工程：CMakeLists、sdkconfig.ili9341、partitions.csv
├── script/                   # build-ili9341.ps1 / .sh
├── release/esp/              # 编译产物
└── docs/porting-plan.md      # 本文件
```

原则：**上游源码不改**。平台相关代码全部放在 `src/esp/`，CMake 直接引用 `refs/opendune/src/*.c`，排除不需要的平台文件。必须改的上游文件，按 tiny386hen 的 overlay 做法，复制到 `overlay/` 后加 `#if defined(ESP_PLATFORM)` 分支，CMake 用副本替换原文件。目前只有 `timer.c` 需要这样处理。

引擎与板级驱动之间用 `opendune_port.h` 解耦：引擎通过 `OpenDUNE_Port_PresentFrame()` 和 `OpenDUNE_Port_PollInput()` 输出画面、读取输入。这两个函数在 `port_hooks.c` 中有弱符号默认实现，板级驱动用强符号覆盖即可。

## 6. 平台层设计

### 6.1 编译集成

- 用 `source.list` 中的通用源文件。**排除**：`video_sdl*.c`、`video_win32.c`、`video_dos.c`、`video_atari.c`、`video_osxppc.c`、所有 `dsp_*.c` 和 `midi_*.c`（换成自己的实现）、`thread_*.c`、`error_*.c`、`readdir_*.c`、`crashlog/`、`.s` 汇编文件，以及 `hqx`/`scale2x`（屏幕放大用不到）。
- 定义宏：`ESP_PLATFORM`（IDF 自带）、`DUNE_DATA_DIR="/sdcard/DUNE2"`、`GFX_STORE_DIRTY_AREA_BLOCKS`，以及 `snprintf=snprintf`（防止 `os/strings.h` 用 glibc 专有属性重复声明 snprintf）。`opendune.c` 单独加 `main=opendune_main`。
- M0 实测：上游 `src/` 里有 `string.h`、`file.h` 等与 C 库同名的头文件，用 `-I` 引入会遮住系统的 `<string.h>`。必须改用 `-iquote`。
- M0 实测：上游在非 Windows 平台上从 `$HOME` 推导 ini 和存档目录（`$HOME/.config/opendune/`）。启动时执行 `setenv("HOME", "/sdcard")`，上游代码就不用改。
- 平台条件分支主要集中在 `opendune.c`（`_WIN32`、`TOS`、`DOS`、`__APPLE__`）和 `file.c`（`TOS/DOS` 路径分隔符、`_WIN32`、`__HAIKU__` 个人目录），ESP 走 POSIX 分支，个别地方新增 `ESP_PLATFORM` 分支。
- 上游使用 Makefile 加 configure，没有现成的 CMake 文件，需要自己写 `main/CMakeLists.txt` 列出源文件。

### 6.2 主循环与定时器（关键）

上游的模型是单线程主循环。`SleepAndProcessBackgroundTasks()` 阻塞到下一个定时器节拍，然后调用 `Timer_InterruptRun()`。定时器回调包括 `Timer_Tick`（60Hz）、`Video_Tick`（按帧率）和 `MPU_Interrupt`（120Hz）。

- **采用 Haiku 分支的写法**，它最干净：用 `esp_timer_get_time()` 计算下一个触发点，`vTaskDelayUntil()` 或 `esp_rom_delay_us()` 等待，然后在**游戏任务自己的上下文**中执行 `Timer_InterruptRun()`。这样不需要信号或中断，也没有竞争问题。
- `Timer_GetTime()` 使用 `gettimeofday()` 或 `esp_timer_get_time()`。
- 游戏任务：`xTaskCreatePinnedToCore(opendune_task, "dune", 64*1024, ..., 5, NULL, 1)`，栈放在 PSRAM（`CONFIG_SPIRAM_ALLOW_STACK_EXTERNAL_MEMORY`），先给 64KB，之后用 `uxTaskGetStackHighWaterMark` 测量后再收紧。
- 上游的 `exit()` 调用：改为 `esp_restart()` 或回到启动菜单。

### 6.3 视频 `video_esp.c`

- `Video_GetFrameBuffer()`：返回放在 PSRAM 的 64KB 8bpp 帧缓冲，也就是 SCREEN_0。
- `Video_SetPalette()`：维护 256 项 RGB565 查找表（6bit VGA 值扩展后转 565，预先做字节交换以符合 SPI 的大端顺序），并标记整屏重绘。
- `Video_Tick()`：
  1. 处理输入队列（见 6.5）。
  2. 根据 `g_dirty_blocks` 和 `GFX_Screen_GetDirtyArea()` 找出脏行区间，逐条带把 8bpp 转成 RGB565，写入**内部 RAM 中的 DMA 双缓冲**（例如 320×40×2 = 25.6KB × 2），调用 `esp_lcd_panel_draw_bitmap()`。
  3. 调用 `GFX_Screen_SetClean(SCREEN_0)`。
- 推屏放在单独任务中（core 0），和游戏逻辑（core 1）并行。参考 tiny386hen 的 `vga_task` 加 `lcd_wait_flush_done()`。
- 带宽估算：整帧 320×200×2B = 128KB。SPI 60MHz 约 7.5MB/s，整帧约 17ms，理论约 55fps。实际有局部刷新，RTS 场景通常远低于整帧传输量。
- 鼠标光标由引擎自己画进 SCREEN_0，驱动不需要硬件光标。
- `Video_SetOffset()`：只在片头和片尾滚动时使用，按偏移读取帧缓冲即可。

### 6.4 音频

**音效（DSP）**：`DSP_Play(data)` 收到的是 VOC 块（8bit 无符号 PCM，采样率由 VOC 头给出，通常在 11kHz 左右）。

- `dsp_esp.c` 解析 VOC 头（采样率 = `1000000 / (256 - data[4])`，与 `dsp_sdl.c` 相同；各文件的采样率差别很大，所以必须重采样），把数据交给 I2S 任务。
- I2S 固定 22050Hz 或 44100Hz 16bit，在混音回调里用线性插值重采样后输出。`DSP_GetStatus()` 返回播放状态。
- `i2s.c` 沿用 tiny386hen 的 `i2s_task` 结构和音量控制。

**音乐（MIDI）**：上游用 `mt32mpu.c` 解析 XMI，再通过 `midi_send()` 发出 MIDI 消息。M0 实测：线程和信号量只在 `_WIN32` 下使用；在其他平台上，`MPU_Interrupt` 通过 `Timer_Add(…, 1000000/120)` 在游戏任务中驱动，所以**不需要** `thread_freertos.c`。

| 阶段 | 方案 | 说明 |
|---|---|---|
| M1 | `midi_esp.c` 空实现 | 先让游戏跑起来 |
| M2 | **MIDI → OPL2 FM** | 复用 tiny386hen 已经集成的 `emu8950`（MIT 许可），加 GM→OPL 音色库（如 GENMIDI 风格的 128 音色表）。内存占用小，音色接近 DOS AdLib 的感觉。 |
| M3（可选） | TinySoundFont + 小型 SF2 | 音质更好，但 SF2 需要占用若干 MB PSRAM，CPU 开销也更大 |
| 备选 | 外接 MIDI 芯片（SAM2695 / VS1053） | 用 UART 31250 波特率发送 `midi_send` 的数据，软件最简单 |

OPL 合成和 PCM 音效在同一个 I2S 混音回调里叠加输出。

> 实际实现（M4）：没有走 MIDI → OPL 音色表的路线，而是直接播放游戏自带的 AdLib `.ADL` 音乐（AdPlug 的 Westwood ADL 播放器 + fmopl），音色与 DOS 原版一致。`midi_esp.c` 已删除，由 `port/mpu_adl.c` 实现 `MPU_*` 接口；emu8950 因 CPU 开销太大没有采用，详见第 7 节 M4。

### 6.5 输入

- `usb_input.c` 来自 tiny386hen：
  - 鼠标的相对位移累加后限制在 `Video_Mouse_SetRegion()` 设定的范围内，然后调用 `Mouse_EventHandler(x, y, left, right)`。
  - 键盘的 HID 用法码转成 **PC 扫描码**（上游的 `Video_Key_Callback` 接收的是 set-1 扫描码，抬起时加 0x80），然后调用 `Input_EventHandler()`。tiny386hen 已有 HID→Linux keycode 表，再加一张 keycode→set-1 表即可（基本一一对应）。
- **线程安全**：USB 回调运行在 USB 任务中，事件通过 FreeRTOS 队列送到游戏任务，在 `Video_Tick()` 里统一处理。这和 SDL 版在 `Video_Tick` 中轮询事件的写法一致，引擎本身不需要加锁。
- 后续可选：电阻或电容触摸屏，映射为鼠标左键（Dune II 基本只用左键）。

### 6.6 文件与存储

- `storage.c`：SDMMC 4-bit 挂载 FAT32 到 `/sdcard`，沿用 tiny386hen 的上拉和 CRC 包装处理。
- SD 卡目录：

```
/sdcard/DUNE2/          ← DUNE.PAK ENGLISH.PAK ATRE.PAK ... (Dune II 1.07 原版文件)
/sdcard/.config/opendune/ ← opendune.ini（可选）、存档 _SAVE000.DAT …（由 HOME=/sdcard 推导）
```

- 上游的 `File_*` 用 `fopen`/`fseek`/`fread` 访问 PAK，ESP-IDF 的 VFS 可以直接支持。
- FAT 文件名大小写：上游会尝试大写和小写两种文件名，FATFS 本身不区分大小写，没有问题。
- `readdir.c`：读取存档列表时用到，ESP-IDF 提供 `opendir`/`readdir`，走 POSIX 分支即可。
- 打开 `CONFIG_FATFS_LFN_HEAP` 和足够的 `CONFIG_FATFS_MAX_LFN`。

### 6.7 线程（M0 实测：不需要）

`os/thread.h` 只在 `_WIN32` 下声明接口，非 Windows 平台上 MPU 走定时器回调。如果以后想把 OPL 合成挪到独立任务，再按 FreeRTOS 实现即可。

### 6.8 内存策略

- `CONFIG_SPIRAM_USE_MALLOC=y`：大于 16KB 的分配自动进入 PSRAM。
- `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=y`：给大静态数组（`s_factoryWindowWsaBuffer[64000]`、`g_map`、`g_mapTileID` 等）加 `EXT_RAM_BSS_ATTR`。这需要补丁，或在链接脚本片段中按目标文件整体放到 PSRAM。
- 内部 SRAM 只留给：LCD DMA 缓冲、I2S DMA、FreeRTOS、USB 和 SDMMC 驱动、热点小表（如 RGB565 调色板）。
- 启动后打印 `heap_caps_get_free_size(MALLOC_CAP_SPIRAM / INTERNAL)`，进入关卡后再记录一次，确认峰值。

### 6.9 M0 上板实测（2026-11-26）

- **游戏数据改放在 Flash。** 参考板的 SD 卡存的是 tiny386hen 的 DOS 裸盘镜像，不是 FAT32 卷；而游戏数据只有 8.7MB，所以放进 16MB Flash 中的 `gamedata` 分区（0x310000 起，13MB，带磨损均衡的 FAT），挂载在 `/data`。
  - 构建时由 `gamesrc/` 生成 `release/esp/gamedata.bin`，单独烧录，不进合并镜像，所以固件里没有游戏数据。
  - 存档写在 `/data/.config/opendune/`。
- **引擎任务的栈必须放在内部 RAM。** 引擎会写 Flash 上的 FAT（例如创建存档目录）。擦写 Flash 时要冻结 cache，ESP-IDF 不允许栈在 PSRAM 的任务这样做，会触发 `s_task_stack_is_sane_when_cache_frozen` 断言。现在是 64KB 内部 RAM，开机时内部 RAM 空闲约 370KB。
- **启动结果：** 加载 156 个数据文件，字符串、图形、调色板都初始化完成，运行 20 秒以上无崩溃。
  - 日志里有 `DUNE V1.0 message file detected`：这份数据的消息文件是 v1.0 格式，OpenDUNE 能识别。
  - `OPTIONS.CFG` 不存在是首次运行的正常现象。

### 6.10 USB 与 Flash 读取冲突（2026-11-26）

- **现象：** 卡在选家族界面；随后鼠标完全失效。日志显示 `EXT_HUB: Device 1 ... Interrupt transfer failed`、`Device is not working properly, wait device removal`。
- **原因：** 鼠标挂在一个 USB Hub 后面。`esp_partition_read()`/`esp_flash_read()` 每次读都会关闭 cache，期间不在内部 RAM 的代码（包括 USB 主机中断）全部停顿。引擎在片头和选家族界面（`Voice_LoadVoices(5)`）大量读取游戏数据时，Hub 的中断传输失败，ESP-IDF 随即判定 Hub 失效，Hub 后面的鼠标也跟着掉线。所以选家族界面并不是真的卡死，而是点击已经收不到了。
- **修复：** 游戏数据改为只读 FAT 镜像（`fatfsgen.py`，不再用磨损均衡），通过 `esp_partition_mmap()` 映射整个分区，用自写的 diskio 直接从映射区 `memcpy` 扇区，读取走普通 cache，不会停顿中断。存档单独放到 1MB 的 `savedata` 分区（磨损均衡 FAT，挂载在 `/save`），只在存档时写 Flash。
- **结果：** 50 秒启动和片头过程中零 USB 错误。修复后首次启动时出现过一次鼠标传输错误，但 3 秒后自动断开并重新识别，不再整条 Hub 失效。
- **后续实测：** 之后 Hub 在 90 秒时又失效了一次，说明 Flash 读取不是唯一原因。新增 `usb_recover` 任务：HID 设备丢失 2 秒（或开机后迟迟没有设备）时，对 USB 根端口断电再上电，让主机重新枚举 Hub。重试间隔 5 秒，3 次后放慢到 30 秒。
- **硬件状态：** 临时烧回 tiny386hen 对照，结果它在同一块板上同样失败（`ENUM: [1:4] CHECK_SHORT_DEV_DESC FAILED`，即 Hub 第 4 口上的鼠标不响应）。所以这次失败来自硬件状态，不是本固件：芯片反复复位时 USB 不断电，Hub 和鼠标得不到干净的上电过程。根端口断电只能让 Hub 重新枚举，切不断 Hub 下游鼠标的电源，需要物理断电或重新插拔才能恢复。2026-11-26 物理断电重启后，鼠标恢复正常。

## 7. 里程碑

| 编号 | 内容 | 验收标准 |
|---|---|---|
| **M0** 骨架 ✅ | 建立仓库结构、submodule、CMake、sdkconfig、分区表、构建脚本；只编译上游的通用源文件，平台层先用桩函数 | `idf.py build` 通过，链接无缺失符号。实测：引擎源文件 0 警告；应用镜像 542KB；内部 DIRAM 只用了 68KB；引擎 .bss 共 124KB，已放进 PSRAM |
| **M1** 启动 ✅ | 实现 LCD 驱动和显示任务（游戏数据在 M0 已改放 Flash） | 屏幕显示 Westwood 片头或主菜单，串口无崩溃。实测：串口无崩溃；显示任务每 5 秒 20–60 次更新，LCD 忙碌 10–29%；整帧约 24ms（最高约 42fps）；2026-11-26 上板确认片头和主菜单显示正常 |
| **M2** 可玩 | 接入 USB 鼠标和键盘输入，实现存档读写 | 能进入第 1 关、造建筑、出兵、存档后读档。实现：移植 tiny386hen 的 USB HID（boot 协议，鼠标报告格式自动识别），事件经队列在 `Video_Tick` 中交给引擎；鼠标 2 个计数 = 1 像素；按键转成 PC set-1 扫描码，扩展键加 0xE0 前缀。实测：读 Flash 上的游戏数据时会暂停在 Flash 中运行的代码（包括 USB 中断），与 USB 枚举撞上会导致 `CHECK_SHORT_DEV_DESC` 失败，所以引擎启动前先等 USB 枚举完成（最多 3 秒）。鼠标（056e:00e3）2026-11-26 上板确认移动和点击正常；键盘、存档和读档待验证 |
| **M3** 音效 ✅ | 实现 I2S 和 DSP，播放 VOC | 爆炸、开火音效和 Mentat 语音正常。实现：I2S 22050Hz 16bit 立体声（引脚同 tiny386hen：BCLK=41 WS=42 DOUT=40，无 MCLK、无 codec）；`dsp_esp.c` 解析 VOC 并线性插值重采样，由 core 0 上的音频任务拉取；串口运行稳定；2026-11-26 上板确认片头旁白和音效正常 |
| **M4** 音乐 ✅ | 播放原版 AdLib（ADL）音乐：用 AdPlug 的 Westwood ADL 播放器（来自 ScummVM）加 fmopl OPL2 模拟，在 I2S 中混音 | 主菜单和关卡音乐可听，节奏正确。实现：`port/mpu_adl.c` 替换上游 `mt32mpu.c`（`MPU_*` 接口），`driver.c` 用 overlay 改成加载 `.ADL`；音乐和 ADL 音效共用同一个播放器，在 core 1 的音频任务中按每秒 72 次驱动。实测：emu8950 占约 60% 的 CPU，换成 fmopl 后降到 9–17%（PC 上快约 2.7 倍）；`tools/adl_render` 可以在 PC 上把曲目渲染成 WAV 来测试。2026-11-26 上板确认音乐正常 |
| **M5** 优化与打磨 | 局部刷新调优、帧率统计（F8）、内存和栈收紧、ini 配置、启动菜单和错误提示（缺数据文件时在屏幕上显示） | 典型场景 30fps 以上，连续运行 1 小时无异常 |

## 8. 风险与对策

| 风险 | 对策 |
|---|---|
| 上游代码默认 `int` 和指针宽度、`#pragma pack` 等可移植性问题 | ESP32-S3 是 32 位小端，与上游的 32 位 x86 构建相同，风险低；开启 `-Wall` 逐个处理警告 |
| `config.c` 和 `opendune.c` 中的平台分支（`#ifdef _WIN32`、`TOS` 等）遗漏 | 在 M0 阶段 grep 全部平台宏，逐个定位并归入 `ESP_PLATFORM` |
| PSRAM 访问延迟影响帧缓冲转换速度 | 转换按 32 字节对齐的行块处理，利用 cache；必要时把 SCREEN_0 放在内部 RAM（64KB，可行但很紧张） |
| 游戏任务栈溢出 | 先给 64KB 并开启栈溢出检测（canary），实测后再调整 |
| SPI 与 SDMMC 同时 DMA 的带宽竞争 | 两者在不同外设上；读 PAK 时加锁或缓存，只在加载阶段集中读取 |
| 版权 | 仓库只包含 GPLv2 代码；README 明确说明用户需要自备 Dune II 1.07 数据；release 不包含任何游戏资源 |

## 9. 许可证

- OpenDUNE：GPLv2，所以本项目整体按 **GPLv2** 发布。
- 从 tiny386hen 借用的驱动代码：采用 BSD 风格许可（Copyright Chunhui He），与 GPLv2 兼容；需要在借用的文件中保留原版权声明，并在 `copyright/` 目录中附上许可证全文。
- AdPlug `adl.cpp`（Westwood ADL 播放器，源自 ScummVM）：GPLv2+ / LGPL-2.1+，与 GPLv2 兼容；原样收录在 `third_party/adplug/`。
- fmopl（MAME 的 OPL2 模拟器，取自 tiny386/QEMU）：LGPL-2.1+，与 GPLv2 兼容；原样收录在 `third_party/fmopl/`。
- 游戏数据（Westwood/EA 版权）：**不分发**。

## 10. 待确认事项

1. 开发板是否与 tiny386hen 的 ILI9341 板完全一致（引脚、PSRAM 是 8MB OPI 还是 2MB QSPI）？
2. 音乐方案：先做 OPL2（M4），还是直接外接 MIDI 芯片？
3. 是否需要触摸屏或其他无 USB 的输入方式？
4. 以后是否要支持 ESP32-P4（MIPI-DSI 加 PPA 硬件 3 倍缩放到 960×600）？如果需要，平台层要按 `board_*.h` 和驱动多实现的方式预留。
