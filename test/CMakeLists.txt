# E3oF test executable — links core + mock platform

add_executable(e3of_test
    test_main.c
    test_crc.c
    test_init.c
    test_readwrite.c
    test_sync.c
    test_cleanup.c
    test_powerloss.c
    test_multi_instance.c
    test_bankswap.c
)

target_include_directories(e3of_test
    PRIVATE
        ${PROJECT_SOURCE_DIR}/core
        ${PROJECT_SOURCE_DIR}/platform/mock
        ${PROJECT_SOURCE_DIR}/config
)

target_link_libraries(e3of_test PRIVATE e3of_core e3of_platform_mock)

target_compile_definitions(e3of_test PRIVATE E3OF_CONFIG_TEST=1)
