# CMake toolchain file for ARM bare-metal (arm-none-eabi-gcc)
#
# Usage:
#   cmake -B build -G Ninja \
#       -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
#       -DPLATFORM=stm32h5

set(CMAKE_SYSTEM_NAME      Generic)
set(CMAKE_SYSTEM_PROCESSOR  ARM)

# Default to arm-none-eabi- prefix; override via CROSS_COMPILE env or cache
if(NOT DEFINED CROSS_COMPILE)
    set(CROSS_COMPILE "arm-none-eabi-" CACHE STRING "Cross-compiler prefix")
endif()

find_program(CMAKE_C_COMPILER   NAMES ${CROSS_COMPILE}gcc   PATHS ENV PATH)
find_program(CMAKE_CXX_COMPILER NAMES ${CROSS_COMPILE}g++   PATHS ENV PATH)
find_program(CMAKE_ASM_COMPILER NAMES ${CROSS_COMPILE}gcc   PATHS ENV PATH)
find_program(CMAKE_OBJCOPY      NAMES ${CROSS_COMPILE}objcopy PATHS ENV PATH)
find_program(CMAKE_OBJDUMP      NAMES ${CROSS_COMPILE}objdump PATHS ENV PATH)
find_program(CMAKE_SIZE         NAMES ${CROSS_COMPILE}size    PATHS ENV PATH)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# ARM Cortex-M33 with FPU (STM32H563)
set(COMMON_FLAGS "-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 -ffunction-sections -fdata-sections")
set(CMAKE_C_FLAGS_INIT   "${COMMON_FLAGS}")
set(CMAKE_ASM_FLAGS_INIT "${COMMON_FLAGS}")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-Wl,--gc-sections -specs=nosys.specs -specs=nano.specs")
