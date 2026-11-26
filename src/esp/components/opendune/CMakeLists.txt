# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 OpenDUNE4ESP32S3 contributors

# OpenDUNE engine as an ESP-IDF component.
#
# Upstream sources come from refs/opendune (git submodule, unmodified).
# Files that need ESP changes are replaced by copies in overlay/.
# Platform drivers (video, digital sound, AdLib music) live in port/.

set(OPENDUNE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../refs/opendune")
get_filename_component(OPENDUNE_ROOT "${OPENDUNE_ROOT}" ABSOLUTE)
set(OD "${OPENDUNE_ROOT}/src")

if(NOT EXISTS "${OD}/opendune.c")
    message(FATAL_ERROR "refs/opendune is missing. Run: git submodule update --init --recursive")
endif()

# Portable upstream sources (mirrors refs/opendune/source.list for a POSIX
# target without SDL, minus the per-platform drivers replaced by port/).
set(OPENDUNE_UPSTREAM_SOURCES
    animation.c
    audio/sound.c
    codec/format40.c
    codec/format80.c
    config.c
    crashlog/crashlog.c
    crashlog/crashlog_none.c
    cutscene.c
    explosion.c
    file.c
    gfx.c
    gui/editbox.c
    gui/font.c
    gui/gui.c
    gui/mentat.c
    gui/security.c
    gui/viewport.c
    gui/widget.c
    gui/widget_click.c
    gui/widget_draw.c
    house.c
    ini.c
    inifile.c
    input/input.c
    input/mouse.c
    load.c
    map.c
    object.c
    opendune.c
    os/endian.c
    os/error.c
    os/readdir.c
    pool/house.c
    pool/structure.c
    pool/team.c
    pool/unit.c
    save.c
    saveload/house.c
    saveload/info.c
    saveload/map.c
    saveload/object.c
    saveload/saveload.c
    saveload/scenario.c
    saveload/scriptengine.c
    saveload/structure.c
    saveload/team.c
    saveload/unit.c
    scenario.c
    script/general.c
    script/script.c
    script/structure.c
    script/team.c
    script/unit.c
    sprites.c
    string.c
    structure.c
    table/actioninfo.c
    table/animation.c
    table/explosion.c
    table/houseanimation.c
    table/houseinfo.c
    table/landscapeinfo.c
    table/movementtype.c
    table/selectiontype.c
    table/sound.c
    table/structureinfo.c
    table/teamaction.c
    table/tilediff.c
    table/unitinfo.c
    table/widget.c
    table/widgetinfo.c
    table/windowdesc.c
    team.c
    tile.c
    tools.c
    unit.c
    video/video_fps.c
    wsa.c
)
# Replaced by overlay/: timer.c, audio/driver.c
# Replaced by port/: audio/mt32mpu.c (mpu_adl.c: AdLib ADL music instead of MIDI)

list(TRANSFORM OPENDUNE_UPSTREAM_SOURCES PREPEND "${OD}/")

# rev.c is generated from rev.c.in (upstream does this in its Makefile).
# Skipped during IDF's early requirements expansion (script mode).
set(OPENDUNE_REV_FILE "${CMAKE_CURRENT_BINARY_DIR}/rev.c")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
execute_process(
    COMMAND git -C "${OPENDUNE_ROOT}" describe --always --dirty
    OUTPUT_VARIABLE OPENDUNE_REV
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
if(NOT OPENDUNE_REV)
    set(OPENDUNE_REV "norev000")
endif()
file(READ "${OD}/rev.c.in" OPENDUNE_REV_C)
string(REPLACE "!!VERSION!!" "esp32s3-${OPENDUNE_REV}" OPENDUNE_REV_C "${OPENDUNE_REV_C}")
string(REPLACE "!!MODIFIED!!" "1" OPENDUNE_REV_C "${OPENDUNE_REV_C}")
file(GENERATE OUTPUT "${OPENDUNE_REV_FILE}" CONTENT "${OPENDUNE_REV_C}")
endif()

idf_component_register(
    SRCS
        ${OPENDUNE_UPSTREAM_SOURCES}
        "${OPENDUNE_REV_FILE}"
        "overlay/timer.c"
        "overlay/driver.c"
        "port/video_esp.c"
        "port/dsp_esp.c"
        "port/port_hooks.c"
        "port/mpu_adl.c"
        "port/adl_music.cpp"
        "third_party/fmopl/fmopl.c"
    INCLUDE_DIRS
        "port"
        "${OPENDUNE_ROOT}/include"
    PRIV_INCLUDE_DIRS
        "third_party/adplug"
        "third_party/adplug_shim"
        "third_party/fmopl"
    REQUIRES
        esp_timer
        esp_psram
        heap
        freertos
    LDFRAGMENTS
        linker.lf
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    # Game data (Dune II 1.07 files) on the flash FAT partition "gamedata"
    DUNE_DATA_DIR="/data"
    # Keep upstream from redeclaring snprintf/vsnprintf with glibc-only attributes
    snprintf=snprintf
    # Per-line dirty blocks (upstream enables this for Atari only) for partial LCD updates
    GFX_STORE_DIRTY_AREA_BLOCKS
    # Music and MIDI-style sound effects from the original AdLib .ADL files
    OPENDUNE_MUSIC_ADL
)

# Upstream src/ has string.h, file.h, ... that would shadow the C library headers
# if added with -I; -iquote makes them visible to #include "..." only.
target_compile_options(${COMPONENT_LIB} PRIVATE "-iquote" "${OD}")

# Upstream is C89-era code: don't let IDF's -Werror=all stop the build on its warnings
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wno-error
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-unused-function
    -Wno-format-truncation
    -Wno-stringop-truncation
    -Wno-char-subscripts
    -Wno-maybe-uninitialized
)

# overlay/driver.c lives outside src/audio/: let its relative includes
# ("dsp.h", "../os/math.h", ...) resolve against the upstream audio/ directory
set_source_files_properties("overlay/driver.c" PROPERTIES COMPILE_OPTIONS "-iquote;${OD}/audio")

# main() of the engine becomes opendune_main(), started from app_main's task
set_source_files_properties("${OD}/opendune.c" PROPERTIES COMPILE_DEFINITIONS "main=opendune_main")
