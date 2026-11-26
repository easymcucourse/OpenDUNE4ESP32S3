# 版权和许可证说明

## 本项目

- 项目：OpenDUNE4ESP32S3
- 许可证：**GNU GPL-2.0**（全文见根目录 `LICENSE`）
- 本项目把 OpenDUNE 引擎（GPL-2.0）移植到 ESP32-S3。引擎和本项目代码链接成同一个固件，所以本项目自己写的代码也以 GPL-2.0 发布。
- 源文件头部用 `SPDX-License-Identifier` 标明各自的许可证。

本项目是独立的第三方移植项目，与 OpenDUNE 官方项目、Westwood Studios、Electronic Arts，以及 Dune 商标的持有人都没有从属、维护、背书或官方发布关系。"Dune" 和 "Dune II" 是各自所有者的商标，本项目只用它们说明兼容对象。

## 第三方组件

第三方组件仍然遵循各自的原始许可证，本项目的 GPL-2.0 不改变它们的授权条款。

| 组件 | 路径 / 来源 | 许可证 | 许可证副本 | 状态 |
| --- | --- | --- | --- | --- |
| OpenDUNE | `refs/opendune`（submodule，`ebea79a`） | GPL-2.0 | `OPENDUNE-COPYING.txt` | 已使用 |
| OpenDUNE `timer.c`（修改版） | `src/esp/components/opendune/overlay/timer.c` | GPL-2.0 | `OPENDUNE-COPYING.txt` | 已使用，改动见文件头 |
| ESP-IDF v5.5.1 | 构建环境（Espressif） | Apache-2.0 | `ESP-IDF-LICENSE.txt` | 已使用 |
| FreeRTOS Kernel | ESP-IDF `components/freertos` | MIT | `FREERTOS-LICENSE.txt` | 已使用 |
| esp_lcd_ili9341 | ESP 组件注册表 `espressif/esp_lcd_ili9341` | Apache-2.0 | 见组件包内 `LICENSE` | 已使用（M1） |
| tiny386hen ILI9341 驱动 | `src/esp/main/lcd_ili9341.c`，改编自 [easymcucourse/tiny386hen](https://github.com/easymcucourse/tiny386hen) | BSD-3-Clause（Copyright (c) 2024-2025, Chunhui He） | `TINY386HEN-LICENSE.txt` | 已使用（M1），修改部分为 GPL-2.0 |
| （已移除）upstream `audio/mt32mpu.c` | 被 `port/mpu_adl.c` 替换 | — | — | 不再编译 |
| tiny386hen I2S 输出 | `src/esp/main/audio_i2s.c`，改编自 tiny386hen `i2s.c` | BSD-3-Clause（Copyright (c) 2024-2025, Chunhui He） | `TINY386HEN-LICENSE.txt` | 已使用（M3），修改部分为 GPL-2.0 |
| tiny386hen USB HID 输入 | `src/esp/main/usb_input.c`，改编自 tiny386hen `usb_input.c` | BSD-3-Clause（Copyright (c) 2024-2025, Chunhui He） | `TINY386HEN-LICENSE.txt` | 已使用（M2），修改部分为 GPL-2.0 |
| usb_host_hid | ESP 组件注册表 `espressif/usb_host_hid` | Apache-2.0 | 见组件包内 `LICENSE` | 已使用（M2） |
| AdPlug Westwood ADL 播放器 | `src/esp/components/opendune/third_party/adplug/adl.cpp`、`adl.h`（[adplug/adplug](https://github.com/adplug/adplug)，原作者为 ScummVM 项目，未修改） | GPL-2.0-or-later / LGPL-2.1-or-later（双授权） | `ADPLUG-COPYING.LGPL.txt`、`OPENDUNE-COPYING.txt`（GPL） | 已使用（M4） |
| fmopl OPL2 模拟器 | `src/esp/components/opendune/third_party/fmopl/`（tiny386 版本，源自 QEMU 对 MAME fmopl 的分支，未修改） | LGPL-2.1-or-later | 见 `fmopl.c` 文件头；LGPL 全文同 `ADPLUG-COPYING.LGPL.txt` | 已使用（M4） |

ESP-IDF 中其他被链接进固件的组件（newlib、esp_lcd 等）各自的许可证，以 ESP-IDF 源码树中的声明为准。

## 游戏数据

Dune II 的游戏数据（`*.PAK` 等）由 Westwood Studios / Electronic Arts 拥有版权。

- 本仓库、release 固件和合并镜像**都不包含**任何游戏数据。
- 用户需要自备正版 Dune II 1.07 DOS 版的数据文件。
- `.gitignore` 已经排除 `*.PAK` 和 `DUNE2/`，防止误提交。

## 借用或引入第三方代码时

1. 保留原文件的版权声明和许可证头，在下面加一行说明本项目做了哪些修改。
2. 把原许可证全文放进本目录，并更新上面的表格。
3. 只接受与 GPL-2.0 兼容的许可证（BSD、MIT、zlib、LGPL-2.1+、GPL-2.0 等）。GPL-3.0-only 的代码不能并入。

## 已知的灰色地带：Apache-2.0 与 GPL-2.0

FSF 认为 Apache-2.0 与 GPLv2 不兼容（只与 GPLv3 兼容）。本项目和很多 ESP32 上的 GPLv2 项目一样，把 ESP-IDF 和 FreeRTOS 视为目标平台的系统组件，适用 GPLv2 的"系统库例外"。这个解释在法律上没有定论；如果要商业销售或把固件预装到产品中，请先咨询律师。

## 分发固件时（GPL-2.0 第 3 条）

- 每次发布都对应一个 git tag，Release 页面写明这个 tag，或附上源码链接。
- 仓库通过子模块锁定上游 commit，再配合 `script/` 中的构建脚本，可以复现同样的固件。
- 分发时附上本目录和根目录 `LICENSE`。
