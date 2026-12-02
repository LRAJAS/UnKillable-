cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2 CACHE STRING "Board type")
set(PICO_PLATFORM rp2350-arm-s CACHE STRING "RP2350 Cortex-M33")

include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(pifusion_unkillable_fw C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(pifusion_unkillable_fw
    src/main.c
    src/blackbox.c
    src/fft_analyzer.c
    src/field_logger.c
)

target_include_directories(pifusion_unkillable_fw PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/include
)

target_link_libraries(pifusion_unkillable_fw
    pico_stdlib
    pico_multicore
    hardware_adc
    hardware_dma
    hardware_flash
    hardware_sync
    hardware_watchdog
    m
)

# Enable USB-C CDC stdio, disable UART stdio
pico_enable_stdio_usb(pifusion_unkillable_fw 1)
pico_enable_stdio_uart(pifusion_unkillable_fw 0)

# Configure 16 MB QSPI Flash (W25Q128JVE)
target_compile_definitions(pifusion_unkillable_fw PRIVATE
    PICO_FLASH_SIZE_BYTES=16777216
)

pico_add_extra_outputs(pifusion_unkillable_fw)
