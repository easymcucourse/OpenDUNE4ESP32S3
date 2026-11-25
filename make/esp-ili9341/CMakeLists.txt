# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 OpenDUNE4ESP32S3 contributors

cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED BOARD)
    if(DEFINED ENV{BOARD})
        set(BOARD $ENV{BOARD})
    else()
        set(BOARD "ili9341")
    endif()
endif()

if(NOT BOARD STREQUAL "ili9341")
    message(FATAL_ERROR "Only BOARD=ili9341 is supported for now")
endif()

set(OPENDUNE4ESP_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(OPENDUNE4ESP_ROOT "${OPENDUNE4ESP_ROOT}" ABSOLUTE)

if(NOT EXISTS "${OPENDUNE4ESP_ROOT}/refs/opendune/src/opendune.c")
    message(FATAL_ERROR "refs/opendune is missing. Run: git submodule update --init --recursive")
endif()

# Board defaults; idf.py writes the resulting full config to ./sdkconfig (git-ignored)
set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.${BOARD}")

set(EXTRA_COMPONENT_DIRS "${OPENDUNE4ESP_ROOT}/src/esp/components")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(opendune4esp32s3_${BOARD})
