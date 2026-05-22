/**
 * @file    test_multi_instance.c
 * @brief   Multi-instance isolation tests.
 */

#include "e3of.h"
#include "e3of_conf_test.h"
#include "flash_interface_mock.h"
#include "test_framework.h"

/* ------------------------------------------------------------------- */

static const uint32_t inst_a_offsets[] = { 0x000000UL, 0x002000UL };
static const uint32_t inst_b_offsets[] = { 0x004000UL, 0x006000UL, 0x008000UL };

/* ------------------------------------------------------------------- */

TEST(multi_instance_isolation)
{
    E3oF_Instance inst_a;
    E3oF_Instance inst_b;
    E3oF_TestStorage storage_a;
    E3oF_TestStorage storage_b;
    EE_Status     s;

    MockFlash_Init();

    E3oF_TestStorage_Init(&storage_a, inst_a_offsets, 2U, E3OF_TEST_DEFAULT_EEPROM_SIZE);
    E3oF_TestStorage_Init(&storage_b, inst_b_offsets, 3U, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst_a, &storage_a.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    s = E3oF_Init(&inst_b, &storage_b.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t da = 0xAA;
    s = E3oF_Write(&inst_a, 0U, &da, 1U);
    ASSERT_OK(s);

    ASSERT_EQ(E3oF_PendingWrites(&inst_b), 0);

    uint8_t val = 0xFFU;
    s = E3oF_Read(&inst_b, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, 0U);

    s = E3oF_Read(&inst_a, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, da);

    uint8_t db = 0xBB;
    s = E3oF_Write(&inst_b, 0U, &db, 1U);
    ASSERT_OK(s);

    s = E3oF_Read(&inst_a, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, da);

    s = E3oF_Read(&inst_b, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, db);

    MockFlash_DeInit();
}

TEST(multi_instance_different_flash_spaces)
{
    E3oF_Instance inst_a;
    E3oF_Instance inst_b;
    E3oF_TestStorage storage_a;
    E3oF_TestStorage storage_b;
    EE_Status     s;

    MockFlash_Init();

    E3oF_TestStorage_Init(&storage_a, inst_a_offsets, 2U, 12U);
    E3oF_TestStorage_Init(&storage_b, inst_b_offsets, 3U, 24U);

    s = E3oF_Init(&inst_a, &storage_a.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    s = E3oF_Init(&inst_b, &storage_b.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t data_a = 0x11;
    uint8_t data_b = 0x55;

    s = E3oF_Write(&inst_a, 0U, &data_a, 1U);
    ASSERT_OK(s);
    s = E3oF_Sync(&inst_a);
    ASSERT_OK(s);

    s = E3oF_Write(&inst_b, 13U, &data_b, 1U);
    ASSERT_OK(s);
    s = E3oF_Sync(&inst_b);
    ASSERT_OK(s);

    E3oF_Instance inst_a_reinit;
    E3oF_Instance inst_b_reinit;
    E3oF_TestStorage storage_a_reinit;
    E3oF_TestStorage storage_b_reinit;

    E3oF_TestStorage_Init(&storage_a_reinit, inst_a_offsets, 2U, 12U);
    E3oF_TestStorage_Init(&storage_b_reinit, inst_b_offsets, 3U, 24U);

    s = E3oF_Init(&inst_a_reinit, &storage_a_reinit.config, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    s = E3oF_Init(&inst_b_reinit, &storage_b_reinit.config, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    uint8_t val_a;
    uint8_t val_b;

    s = E3oF_Read(&inst_a_reinit, 0U, &val_a, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val_a, data_a);

    s = E3oF_Read(&inst_b_reinit, 13U, &val_b, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val_b, data_b);

    s = E3oF_Read(&inst_a_reinit, 13U, &val_b, 1U);
    ASSERT_EQ(s, EE_INVALID_VIRTUALADDRESS);

    MockFlash_DeInit();
}
