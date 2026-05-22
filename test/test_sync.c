/**
 * @file    test_sync.c
 * @brief   Sync tests: commit, coalescing, pending writes.
 */

#include "e3of.h"
#include "e3of_conf_test.h"
#include "flash_interface.h"
#include "flash_interface_mock.h"
#include "test_framework.h"

/* ------------------------------------------------------------------- */

#define TEST_PAGE_HEADER_SIZE 64U

TEST(sync_commits)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t data = 0xDE;
    s = E3oF_Write(&inst, 0U, &data, 1U);
    ASSERT_OK(s);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    ASSERT_EQ(E3oF_PendingWrites(&inst), 0);

    E3oF_Instance inst2;
    E3oF_TestStorage storage2;
    E3oF_TestStorage_Init(&storage2, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst2, &storage2.config, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    uint8_t val;
    s = E3oF_Read(&inst2, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, data);

    MockFlash_DeInit();
}

TEST(sync_coalescing)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    for (int i = 0; i < 5; i++) {
        uint8_t val = (uint8_t)i;
        s = E3oF_Write(&inst, 0U, &val, 1U);
        ASSERT_OK(s);
    }

    ASSERT_EQ(E3oF_PendingWrites(&inst), 1);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    uint8_t val;
    s = E3oF_Read(&inst, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, 4);

    MockFlash_DeInit();
}

TEST(pending_writes)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    ASSERT_EQ(E3oF_PendingWrites(&inst), 0);

    uint8_t d = 0x42;
    s = E3oF_Write(&inst, 2U, &d, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(E3oF_PendingWrites(&inst), 1);

    uint8_t d2 = 0x01;
    s = E3oF_Write(&inst, 1U, &d2, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(E3oF_PendingWrites(&inst), 2);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);
    ASSERT_EQ(E3oF_PendingWrites(&inst), 0);

    MockFlash_DeInit();
}

TEST(sync_groups_dirty_bytes_into_12_byte_elements)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t d0 = 0x10;
    uint8_t d11 = 0x1B;
    s = E3oF_Write(&inst, 0U, &d0, 1U);
    ASSERT_OK(s);
    s = E3oF_Write(&inst, 11U, &d11, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(E3oF_PendingWrites(&inst), 2);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);
    ASSERT_EQ(inst.nb_written_elements, 1);

    uint8_t d12 = 0x2C;
    s = E3oF_Write(&inst, 12U, &d12, 1U);
    ASSERT_OK(s);
    s = E3oF_Sync(&inst);
    ASSERT_OK(s);
    ASSERT_EQ(inst.nb_written_elements, 2);

    MockFlash_DeInit();
}

TEST(sync_maps_public_index_zero_to_flash_id_one)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t data = 0xA5U;
    s = E3oF_Write(&inst, 0U, &data, 1U);
    ASSERT_OK(s);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    uint8_t raw[16];
    FI_ReadElement(inst.sector_addrs[inst.current_active_page] + TEST_PAGE_HEADER_SIZE,
                   raw,
                   sizeof(raw));

    uint16_t flash_id = (uint16_t)(raw[0] | ((uint16_t)raw[1] << 8));
    ASSERT_EQ(flash_id, 1U);

    MockFlash_DeInit();
}
