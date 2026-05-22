/**
 * @file    test_init.c
 * @brief   Initialisation tests.
 */

#include "e3of.h"
#include "e3of_conf_test.h"
#include "flash_interface_mock.h"
#include "test_framework.h"

/* ------------------------------------------------------------------- */

TEST(init_forced_erase)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* After forced erase, shadow RAM is zeroed and reads do not touch Flash. */
    uint8_t val = 0xFFU;
    s = E3oF_Read(&inst, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, 0U);

    MockFlash_DeInit();
}

TEST(init_conditional_erase)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    /* First boot: forced erase */
    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Write and sync data */
    uint8_t data = 0xAA;
    s = E3oF_Write(&inst, 0U, &data, 1U);
    ASSERT_OK(s);
    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    /* Simulate standby wakeup: conditional erase should preserve data */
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

TEST(init_derives_sizes_from_shadow_ram_size)
{
    E3oF_Instance inst;
    EE_Status     s;
    uint8_t       shadow[8];
    uint8_t       written_flags[2];
    E3oF_Config   config = {0};

    MockFlash_Init();

    config.sector_offsets = e3of_test_default_offsets;
    config.page_count = PAGES_NUMBER;
    config.shadow_ram = shadow;
    config.shadow_ram_size = (uint16_t)sizeof(shadow);
    config.written_flags = written_flags;

    ASSERT_EQ(E3OF_WRITTEN_FLAGS_SIZE(sizeof(shadow)), sizeof(written_flags));

    s = E3oF_Init(&inst, &config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t value = 0x5AU;
    s = E3oF_Write(&inst, 7U, &value, 1U);
    ASSERT_OK(s);

    s = E3oF_Write(&inst, 8U, &value, 1U);
    ASSERT_EQ(s, EE_INVALID_VIRTUALADDRESS);

    MockFlash_DeInit();
}
