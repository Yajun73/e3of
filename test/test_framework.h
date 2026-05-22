/**
 * @file    test_framework.h
 * @brief   Minimal test framework — macros + extern globals.
 */

#ifndef TEST_FRAMEWORK_H
#define TEST_FRAMEWORK_H

#include <stdio.h>
#include <string.h>
#include "e3of.h"
#include "e3of_instance.h"
#include "e3of_conf_test.h"

/* Global counters */
extern int  g_failures;
extern int  g_passed;
extern const char* g_current_test;

/* Test definition macro */
#define TEST(name) void test_##name(void)

/* Run a test */
#define RUN_TEST(name) do { \
    g_current_test = #name; \
    printf("  %s ... ", #name); \
    fflush(stdout); \
    test_##name(); \
    printf("PASSED\n"); \
    g_passed++; \
} while(0)

/* Assertions */
#define ASSERT(cond) do { \
    if (!(cond)) { \
        printf("\n  FAIL: %s:%d: assertion failed: %s\n", \
               __FILE__, __LINE__, #cond); \
        g_failures++; \
        return; \
    } \
} while(0)

#define ASSERT_EQ(a, b) do { \
    int _a = (int)(a); \
    int _b = (int)(b); \
    if (_a != _b) { \
        printf("\n  FAIL: %s:%d: %s != %s (%d != %d)\n", \
               __FILE__, __LINE__, #a, #b, _a, _b); \
        g_failures++; \
        return; \
    } \
} while(0)

#define ASSERT_OK(status) \
    ASSERT(((status) & EE_STATUSMASK_ERROR) == 0U)

/* Test configuration helpers */
#define E3OF_TEST_DEFAULT_EEPROM_SIZE  36U
#define E3OF_TEST_LARGE_EEPROM_SIZE    312U
#define E3OF_TEST_FLAG_BYTES(size_)    E3OF_WRITTEN_FLAGS_SIZE(size_)

typedef struct {
    E3oF_Config config;
    uint8_t     shadow[E3OF_TEST_LARGE_EEPROM_SIZE];
    uint8_t     written_flags[E3OF_TEST_FLAG_BYTES(E3OF_TEST_LARGE_EEPROM_SIZE)];
} E3oF_TestStorage;

static const uint32_t e3of_test_default_offsets[] = EEPROM_SECTOR_OFFSETS;

static inline void E3oF_TestStorage_Init(E3oF_TestStorage* storage,
                                         const uint32_t* sector_offsets,
                                         uint8_t page_count,
                                         uint16_t shadow_ram_size)
{
    memset(storage, 0, sizeof(*storage));
    storage->config.sector_offsets = sector_offsets != NULL ?
                                     sector_offsets :
                                     e3of_test_default_offsets;
    storage->config.page_count = page_count;
    storage->config.shadow_ram = storage->shadow;
    storage->config.shadow_ram_size = shadow_ram_size;
    storage->config.written_flags = storage->written_flags;
}

#endif /* TEST_FRAMEWORK_H */
