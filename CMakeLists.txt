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

# BlueKitchen BTstack (Classic A2DP Sink + Infineon CYW55310 PatchRAM)
set(BTSTACK_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/Middlewares/Third_Party/btstack)
file(GLOB BTSTACK_SRC_CORE      "${BTSTACK_ROOT}/src/*.c")
file(GLOB BTSTACK_SRC_CLASSIC   "${BTSTACK_ROOT}/src/classic/*.c")
file(GLOB BTSTACK_SRC_BCM       "${BTSTACK_ROOT}/chipset/bcm/*.c")
file(GLOB BTSTACK_SRC_BLUEDROID "${BTSTACK_ROOT}/3rd-party/bluedroid/decoder/srce/*.c")
# Exclude optional codecs/transports not needed for Classic A2DP Sink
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

# Helix fixed-point AAC-LC decoder (no SBR)
set(HELIX_AAC_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/Middlewares/Third_Party/libhelix-aac)
set(HELIX_AAC_SRC
    ${HELIX_AAC_ROOT}/aacdec.c
    ${HELIX_AAC_ROOT}/aactabs.c
    ${HELIX_AAC_ROOT}/bitstream.c
    ${HELIX_AAC_ROOT}/buffers.c
    ${HELIX_AAC_ROOT}/dct4.c
    ${HELIX_AAC_ROOT}/decelmnt.c
    ${HELIX_AAC_ROOT}/dequant.c
    ${HELIX_AAC_ROOT}/fft.c
    ${HELIX_AAC_ROOT}/filefmt.c
    ${HELIX_AAC_ROOT}/huffman.c
    ${HELIX_AAC_ROOT}/hufftabs.c
    ${HELIX_AAC_ROOT}/imdct.c
    ${HELIX_AAC_ROOT}/noiseless.c
    ${HELIX_AAC_ROOT}/pns.c
    ${HELIX_AAC_ROOT}/stproc.c
    ${HELIX_AAC_ROOT}/tns.c
    ${HELIX_AAC_ROOT}/trigtabs.c
)

# Optimize BTstack, Bluedroid SBC, and Helix AAC decoder even in Debug builds so real-time audio never stutters
set_source_files_properties(
    ${BTSTACK_SRC_CORE}
    ${BTSTACK_SRC_CLASSIC}
    ${BTSTACK_SRC_BCM}
    ${BTSTACK_SRC_BLUEDROID}
    PROPERTIES COMPILE_OPTIONS "-O2"
)
set_source_files_properties(
    ${HELIX_AAC_SRC}
    PROPERTIES
        COMPILE_DEFINITIONS "USE_DEFAULT_STDLIB;ARDUINO"
        COMPILE_OPTIONS "-O2;-Wno-unused-variable;-Wno-unused-but-set-variable;-Wno-unused-function"
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    Core/Src/if310_test.c
    Core/Src/audio_out.c
    Core/Src/usb_audio.c
    Core/Src/bt_link_key_flash.c
    Core/Src/bt_a2dp_app.c
    ${BTSTACK_SRC_CORE}
    ${BTSTACK_SRC_CLASSIC}
    ${BTSTACK_SRC_BCM}
    ${BTSTACK_SRC_BLUEDROID}
    ${HELIX_AAC_SRC}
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
    ${HELIX_AAC_ROOT}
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
