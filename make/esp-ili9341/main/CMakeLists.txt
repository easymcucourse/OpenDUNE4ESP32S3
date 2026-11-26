# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 OpenDUNE4ESP32S3 contributors

set(OPENDUNE4ESP_MAIN_SRC "${OPENDUNE4ESP_ROOT}/src/esp/main")

idf_component_register(
    SRCS
        "${OPENDUNE4ESP_MAIN_SRC}/esp_main.c"
        "${OPENDUNE4ESP_MAIN_SRC}/storage.c"
        "${OPENDUNE4ESP_MAIN_SRC}/display.c"
        "${OPENDUNE4ESP_MAIN_SRC}/lcd_ili9341.c"
        "${OPENDUNE4ESP_MAIN_SRC}/audio_i2s.c"
        "${OPENDUNE4ESP_MAIN_SRC}/usb_input.c"
    INCLUDE_DIRS
        "${OPENDUNE4ESP_MAIN_SRC}"
    REQUIRES
        opendune
        fatfs
        sdmmc
        esp_driver_sdmmc
        wear_levelling
        esp_partition
        esp_lcd
        esp_driver_spi
        esp_driver_gpio
        esp_driver_i2s
        usb
        esp_timer
        esp_psram
        esp_system
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -include "${OPENDUNE4ESP_MAIN_SRC}/board_${BOARD}.h")

message(STATUS "OpenDUNE4ESP32S3: BOARD=${BOARD}")
