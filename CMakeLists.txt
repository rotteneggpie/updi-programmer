cmake_minimum_required(VERSION 3.13)

# Initialize the SDK
include(pico_sdk_import.cmake)

project(updi-programmer C CXX ASM)

# Initialize the Raspberry Pi Pico SDK
pico_sdk_init()

# Add executable
add_executable(updi-programmer
    src/main.c
    src/usb_descriptors.c
)

pico_generate_pio_header(updi-programmer ${CMAKE_CURRENT_LIST_DIR}/src/ws2812.pio)

# Use adafruit_kb2040 board
# The PICO_BOARD is defined by the Pico SDK (e.g. via -DPICO_BOARD=adafruit_kb2040 on CMake).
# Manually defining it here causes a re-definition compiler warning.

# Allow overriding WS2812_PIN via CMake
set(WS2812_PIN 17 CACHE STRING "The GPIO pin used for the NeoPixel (WS2812)")
target_compile_definitions(updi-programmer PRIVATE
    WS2812_PIN=${WS2812_PIN}
)

# Allow overriding DEFAULT_BAUD_RATE via CMake
set(DEFAULT_BAUD_RATE 115200 CACHE STRING
    "The default baud rate for the USB-to-Serial bridge")
target_compile_definitions(updi-programmer PRIVATE
    DEFAULT_BAUD_RATE=${DEFAULT_BAUD_RATE}
)

# Add include dir so tinyusb finds our tusb_config.h
target_include_directories(updi-programmer PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/src
)

# Pull in tinyusb device mode and standard libraries
target_link_libraries(updi-programmer
    pico_stdlib
    hardware_uart
    hardware_pio
    pico_unique_id
    tinyusb_device
    tinyusb_board
)

# Disable default stdio USB/UART so we can implement our own raw TinyUSB device
pico_enable_stdio_usb(updi-programmer 0)
pico_enable_stdio_uart(updi-programmer 0)

# Create map/bin/hex/uf2
pico_add_extra_outputs(updi-programmer)
