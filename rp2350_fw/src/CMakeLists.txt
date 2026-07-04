cmake_minimum_required(VERSION 3.13)

# Requires PICO_SDK_PATH set in the environment (pico-sdk >= 2.0.0, with
# RP2350/pico2 support). Not vendored/cloned by this build.
if(NOT DEFINED PICO_SDK_PATH AND DEFINED ENV{PICO_SDK_PATH})
    set(PICO_SDK_PATH "$ENV{PICO_SDK_PATH}")
endif()
if(NOT PICO_SDK_PATH)
    message(FATAL_ERROR "Set the PICO_SDK_PATH environment variable to a pico-sdk >= 2.0.0 checkout")
endif()

# Forgix is a bare RP2354A (not a Pico module); the generic "pico2" board
# file gives sane defaults (RP2350, no board-specific pin conflicts) and can
# be overridden with -DPICO_BOARD=... if needed.
if(NOT DEFINED PICO_BOARD)
    set(PICO_BOARD pico2)
endif()

include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(forgix_t8_fw C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(forgix_t8_fw
    main.c
    usb_descriptors.c
    fpga_ctrl.c
    hex_parser.c
    msc_disk.c
    uart_bridge.c
    debug_log.c
)

# tusb_config.h / pins.h must be visible to TinyUSB and to all sources
target_include_directories(forgix_t8_fw PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(forgix_t8_fw
    pico_stdlib
    pico_unique_id
    pico_bootrom
    tinyusb_device
    tinyusb_board
    hardware_spi
    hardware_uart
    hardware_gpio
    hardware_clocks
)

# Do not use SDK stdio — the device is a composite MSC+CDC TinyUSB device;
# the CDC port carries the raw FPGA UART bridge plus debug_log.c messages,
# not SDK stdio.
pico_enable_stdio_usb(forgix_t8_fw 0)
pico_enable_stdio_uart(forgix_t8_fw 0)

# Generate .uf2 (and .bin, .hex, .map, .dis)
pico_add_extra_outputs(forgix_t8_fw)
