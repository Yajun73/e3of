cmake_minimum_required(VERSION 3.21)
project(E3oF LANGUAGES C)

# Require C11
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

# Platform selection ----------------------------------------------------------
#   -DPLATFORM=mock       → PC testing with RAM-backed flash
#   -DPLATFORM=stm32h5   → STM32H563 production build
if(NOT DEFINED PLATFORM)
    set(PLATFORM "mock" CACHE STRING "Target platform: mock or stm32h5")
endif()

# Build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Build type (Debug, Release, ...)")
endif()

# Warning flags
if(MSVC)
    add_compile_options(/W4 /wd5105)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

# Subdirectories --------------------------------------------------------------
add_subdirectory(core)

if(PLATFORM STREQUAL "mock")
    add_subdirectory(platform/mock)
    add_subdirectory(test)
elseif(PLATFORM STREQUAL "stm32h5")
    add_subdirectory(platform/stm32h5)
else()
    message(FATAL_ERROR "Unknown PLATFORM '${PLATFORM}'. Supported: mock, stm32h5")
endif()
