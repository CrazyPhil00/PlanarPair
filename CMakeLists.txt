cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME CUBEMXV2)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# BlueKitchen BTstack (Classic A2DP Sink + BLE/LE Audio BIS + Infineon CYW55310 PatchRAM)
set(BTSTACK_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/Middlewares/Third_Party/btstack)
file(GLOB BTSTACK_SRC_CORE      "${BTSTACK_ROOT}/src/*.c")
file(GLOB BTSTACK_SRC_CLASSIC   "${BTSTACK_ROOT}/src/classic/*.c")
file(GLOB BTSTACK_SRC_BLE       "${BTSTACK_ROOT}/src/ble/*.c")
file(GLOB BTSTACK_SRC_LE_AUDIO  "${BTSTACK_ROOT}/src/le-audio/*.c")
file(GLOB BTSTACK_SRC_BCM       "${BTSTACK_ROOT}/chipset/bcm/*.c")
file(GLOB BTSTACK_SRC_BLUEDROID "${BTSTACK_ROOT}/3rd-party/bluedroid/decoder/srce/*.c")
# Exclude optional codecs/transports not needed for Classic A2DP Sink + LE Audio offload
list(FILTER BTSTACK_SRC_CORE    EXCLUDE REGEX "btstack_lc3_google\\.c$")
list(FILTER BTSTACK_SRC_CORE    EXCLUDE REGEX "btstack_sample_rate_compensation\\.c$")
list(FILTER BTSTACK_SRC_CORE    EXCLUDE REGEX "hci_transport_em9304_spi\\.c$")
list(FILTER BTSTACK_SRC_CLASSIC EXCLUDE REGEX "btstack_sbc_bluedroid\\.c$")
list(FILTER BTSTACK_SRC_CLASSIC EXCLUDE REGEX "btstack_sbc_encoder_bluedroid\\.c$")
list(FILTER BTSTACK_SRC_CLASSIC EXCLUDE REGEX "hfp_msbc\\.c$")
list(FILTER BTSTACK_SRC_CLASSIC EXCLUDE REGEX "obex_parser\\.c$")
list(FILTER BTSTACK_SRC_CLASSIC EXCLUDE REGEX "pbap_.*\\.c$")
list(FILTER BTSTACK_SRC_CLASSIC EXCLUDE REGEX "goep_.*\\.c$")
list(FILTER BTSTACK_SRC_CLASSIC EXCLUDE REGEX "bnep\\.c$")
list(FILTER BTSTACK_SRC_BLE     EXCLUDE REGEX "le_device_db_tlv\\.c$")
list(FILTER BTSTACK_SRC_BLE     EXCLUDE REGEX "att_db_util\\.c$")

# Optimize BTstack & Bluedroid SBC decoder even in Debug builds so real-time audio never stutters
set_source_files_properties(
    ${BTSTACK_SRC_CORE}
    ${BTSTACK_SRC_CLASSIC}
    ${BTSTACK_SRC_BLE}
    ${BTSTACK_SRC_LE_AUDIO}
    ${BTSTACK_SRC_BCM}
    ${BTSTACK_SRC_BLUEDROID}
    PROPERTIES COMPILE_OPTIONS "-O2"
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    Core/Src/if310_test.c
    Core/Src/if310_offload_probe.c
    Core/Src/if310_bis_test.c
    Core/Src/if310_a2dp_offload.c
    Core/Src/audio_out.c
    Core/Src/usb_audio.c
    Core/Src/bt_a2dp_app.c
    ${BTSTACK_SRC_CORE}
    ${BTSTACK_SRC_CLASSIC}
    ${BTSTACK_SRC_BLE}
    ${BTSTACK_SRC_LE_AUDIO}
    ${BTSTACK_SRC_BCM}
    ${BTSTACK_SRC_BLUEDROID}
    ${BTSTACK_ROOT}/platform/embedded/btstack_run_loop_embedded.c
    ${BTSTACK_ROOT}/platform/embedded/btstack_uart_block_embedded.c
    ${BTSTACK_ROOT}/patchram/CYW55500A1_001.002.032.0211.0125.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    ${BTSTACK_ROOT}/src
    ${BTSTACK_ROOT}/chipset/bcm
    ${BTSTACK_ROOT}/platform/embedded
    ${BTSTACK_ROOT}/3rd-party/bluedroid/decoder/include
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
