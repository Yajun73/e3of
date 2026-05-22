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
void test_init_derives_sizes_from_shadow_ram_size(void);

/* Read/Write */
void test_read_write_shadow(void);
void test_read_uses_shadow_ram_without_flash_access(void);
void test_read_write_range_persists_after_sync(void);
void test_read_your_writes(void);
void test_invalid_virtaddr(void);
void test_large_eeprom_space_over_256_bytes(void);

/* Sync */
void test_sync_commits(void);
void test_sync_coalescing(void);
void test_pending_writes(void);
void test_sync_groups_dirty_bytes_into_12_byte_elements(void);
void test_sync_maps_public_index_zero_to_flash_id_one(void);

/* Cleanup */
void test_cleanup_transfer(void);

/* Power-loss */
void test_powerloss_recovery(void);

/* Multi-instance */
void test_multi_instance_isolation(void);
void test_multi_instance_different_flash_spaces(void);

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
    RUN_TEST(init_derives_sizes_from_shadow_ram_size);

    printf("\nRead/Write:\n");
    RUN_TEST(read_write_shadow);
    RUN_TEST(read_uses_shadow_ram_without_flash_access);
    RUN_TEST(read_write_range_persists_after_sync);
    RUN_TEST(read_your_writes);
    RUN_TEST(invalid_virtaddr);
    RUN_TEST(large_eeprom_space_over_256_bytes);

    printf("\nSync:\n");
    RUN_TEST(sync_commits);
    RUN_TEST(sync_coalescing);
    RUN_TEST(pending_writes);
    RUN_TEST(sync_groups_dirty_bytes_into_12_byte_elements);
    RUN_TEST(sync_maps_public_index_zero_to_flash_id_one);

    printf("\nCleanup:\n");
    RUN_TEST(cleanup_transfer);

    printf("\nPower-loss:\n");
    RUN_TEST(powerloss_recovery);

    printf("\nMulti-instance:\n");
    RUN_TEST(multi_instance_isolation);
    RUN_TEST(multi_instance_different_flash_spaces);

    printf("\nBank swap:\n");
    RUN_TEST(bank_swap);

    MockFlash_DeInit();

    printf("\n===============\n");
    printf("Results: %d passed, %d failed\n", g_passed, g_failures);

    return g_failures > 0 ? 1 : 0;
}
