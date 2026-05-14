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

#endif /* TEST_FRAMEWORK_H */
