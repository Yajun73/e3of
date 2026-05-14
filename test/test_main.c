/**
 * @file    test_main.c
 * @brief   E3oF test runner — PC-native with mock Flash backend.
 */

#include <stdio.h>
#include <stdlib.h>
#include "e3of.h"
#include "e3of_types.h"
#include "flash_interface_mock.h"
#include "test_framework.h"

/* --- Global counters --------------------------------------------------- */

int         g_failures     = 0;
int         g_passed       = 0;
const char* g_current_test = NULL;

/* --- Forward declarations of all test functions ------------------------ */

/* CRC */
void test_crc_known_vectors(void);

/* Init */
void test_init_forced_erase(void);
void test_init_conditional_erase(void);

/* Read/Write */
void test_read_write_shadow(void);
void test_read_your_writes(void);
void test_invalid_virtaddr(void);

/* Sync */
void test_sync_commits(void);
void test_sync_coalescing(void);
void test_pending_writes(void);

/* Cleanup */
void test_cleanup_transfer(void);

/* Power-loss */
void test_powerloss_recovery(void);

/* Multi-instance */
void test_multi_instance_isolation(void);

/* Bank swap */
void test_bank_swap(void);

/* --- Main -------------------------------------------------------------- */

int main(void)
{
    printf("E3oF Test Suite\n");
    printf("===============\n\n");

    MockFlash_Init();

    printf("CRC:\n");
    RUN_TEST(crc_known_vectors);

    printf("\nInit:\n");
    RUN_TEST(init_forced_erase);
    RUN_TEST(init_conditional_erase);

    printf("\nRead/Write:\n");
    RUN_TEST(read_write_shadow);
    RUN_TEST(read_your_writes);
    RUN_TEST(invalid_virtaddr);

    printf("\nSync:\n");
    RUN_TEST(sync_commits);
    RUN_TEST(sync_coalescing);
    RUN_TEST(pending_writes);

    printf("\nCleanup:\n");
    RUN_TEST(cleanup_transfer);

    printf("\nPower-loss:\n");
    RUN_TEST(powerloss_recovery);

    printf("\nMulti-instance:\n");
    RUN_TEST(multi_instance_isolation);

    printf("\nBank swap:\n");
    RUN_TEST(bank_swap);

    MockFlash_DeInit();

    printf("\n===============\n");
    printf("Results: %d passed, %d failed\n", g_passed, g_failures);

    return g_failures > 0 ? 1 : 0;
}
