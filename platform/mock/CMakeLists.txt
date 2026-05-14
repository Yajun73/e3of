# Mock flash backend — RAM-backed, no dependencies

add_library(e3of_platform_mock STATIC
    flash_interface_mock.c
)

target_include_directories(e3of_platform_mock
    PUBLIC
        ${PROJECT_SOURCE_DIR}/core
    PRIVATE
        ${PROJECT_SOURCE_DIR}/config
)

target_link_libraries(e3of_platform_mock PUBLIC e3of_core)

target_compile_definitions(e3of_platform_mock PRIVATE E3OF_CONFIG_TEST=1)
