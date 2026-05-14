# E3oF core library — platform-independent engine + CRC

add_library(e3of_core STATIC
    e3of.c
    e3of_crc.c
)

target_include_directories(e3of_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE
        ${PROJECT_SOURCE_DIR}/config
)

# Select config header based on platform
if(PLATFORM STREQUAL "stm32h5")
    target_compile_definitions(e3of_core PRIVATE E3OF_CONFIG_H5=1)
else()
    target_compile_definitions(e3of_core PRIVATE E3OF_CONFIG_TEST=1)
endif()

# C11 features
target_compile_features(e3of_core PUBLIC c_std_11)
