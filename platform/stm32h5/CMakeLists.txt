# STM32H5 flash interface — production implementation

add_library(e3of_platform_h5 STATIC
    flash_interface_h5.c
)

target_include_directories(e3of_platform_h5
    PUBLIC
        ${PROJECT_SOURCE_DIR}/core
)

target_link_libraries(e3of_platform_h5 PUBLIC e3of_core)

target_compile_definitions(e3of_platform_h5 PRIVATE
    E3OF_CONFIG_H5=1
    STM32H563xx
    USE_HAL_DRIVER
)

# Note: integrator must provide STM32H5 HAL include paths and link against
# the HAL library.  Typically done via a toolchain file or top-level project.
# This CMakeLists assumes the HAL is available via find_package or similar.
