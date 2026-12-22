cmake_minimum_required(VERSION 3.15)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# (A)droid Bootloader: RPi hardware libraries (librpifwcrypto,
# libblockdeviceid, librpi-verity-sign) have no Apple Silicon backend.
# -DMAC_RPI_STUBS=ON builds no-op stubs (port/stubs/) so the tree
# configures and runs on non-RPi arm64 targets; the affected `oem`
# commands report "not supported" at runtime.
# Defaults ON: this is the (A)droid Bootloader fork — Apple Silicon has none
# of the RPi hardware these libraries drive. Pass -DMAC_RPI_STUBS=OFF to link
# the real libraries (e.g. when building the RPi product from this tree).
option(MAC_RPI_STUBS "Use stub implementations of RPi hardware libraries" ON)

if(CMAKE_BUILD_TYPE STREQUAL "Release")
    include(cmake/DebianHardening.cmake)
    include(cmake/RaspberryPiHardening.cmake)
endif()

project(libsparse VERSION 14.0.0 LANGUAGES C CXX)
add_subdirectory(libsparse)
project(asyncio VERSION 14.0.0)
add_subdirectory(libasyncio)
project(fastbootd VERSION 14.0.0 LANGUAGES C CXX)

if(MAC_RPI_STUBS)
    add_library(rpi_hw_stubs STATIC
        port/stubs/rpifwcrypto_stub.c
        port/stubs/rpi_verity_sign_stub.c
        port/stubs/block_device_id_stub.c
    )
    target_include_directories(rpi_hw_stubs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/port/stubs)
    # fastboot links the vendored target name rpi_verity_sign
    add_library(rpi_verity_sign ALIAS rpi_hw_stubs)
    # Cache vars short-circuit the find_path/find_library calls in
    # fastboot/ and rpiidp/, and satisfy their REQUIRED keyword.
    set(BLOCKDEVICEID_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/port/stubs" CACHE PATH "" FORCE)
    set(BLOCKDEVICEID_LIBRARY rpi_hw_stubs CACHE STRING "" FORCE)
    # Cache vars short-circuit cmake/Findrpifwcrypto.cmake for both
    # fastboot/ and rpiidp/ find_package calls.
    set(RPIFWCRYPTO_LIBRARY rpi_hw_stubs CACHE STRING "" FORCE)
    set(RPIFWCRYPTO_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/port/stubs" CACHE PATH "" FORCE)
    set(RPIFWCRYPTO_LIBRARIES rpi_hw_stubs)
    set(RPIFWCRYPTO_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/port/stubs")
    set(MAC_RPI_STUBS_ACTIVE ON)
endif()

add_subdirectory(fastboot)
add_subdirectory(rpiparted)
add_subdirectory(rpiidp)

# Enable CTest for testing support
include(CTest)
enable_testing()
