/**
 * @file    test_readwrite.c
 * @brief   Read/write tests — shadow RAM, read-your-writes, validation.
 */

#include "e3of.h"
#include "e3of_conf_test.h"
#include "flash_interface_mock.h"
#include "test_framework.h"

/* ------------------------------------------------------------------- */

TEST(read_write_shadow)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;
    uint8_t       val[3] = {0};

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Reads are RAM-only after init; forced erase leaves shadow RAM zeroed. */
    val[0] = 0xFFU;
    s = E3oF_Read(&inst, 1U, val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val[0], 0U);

    /* Write a contiguous EEPROM range starting at byte index 0. */
    uint8_t data[3] = {0x11, 0x22, 0x33};
    s = E3oF_Write(&inst, 0U, data, 3U);
    ASSERT_OK(s);

    /* Read should return shadow RAM value (even before sync) */
    s = E3oF_Read(&inst, 0U, val, 3U);
    ASSERT_OK(s);
    ASSERT(memcmp(val, data, 3) == 0);

    MockFlash_DeInit();
}

TEST(read_uses_shadow_ram_without_flash_access)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;
    uint8_t       val;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t data = 0x42U;
    s = E3oF_Write(&inst, 0U, &data, 1U);
    ASSERT_OK(s);

    MockFlash_ResetReadCount();
    s = E3oF_Read(&inst, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, data);
    ASSERT_EQ(MockFlash_GetReadCount(), 0U);

    MockFlash_DeInit();
}

TEST(read_write_range_persists_after_sync)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t data[2] = {0xA5, 0x5A};
    s = E3oF_Write(&inst, 1U, data, 2U);
    ASSERT_OK(s);
    ASSERT_EQ(E3oF_PendingWrites(&inst), 2);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    E3oF_Instance inst2;
    E3oF_TestStorage storage2;
    E3oF_TestStorage_Init(&storage2, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst2, &storage2.config, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    uint8_t val[2] = {0};
    s = E3oF_Read(&inst2, 1U, val, 2U);
    ASSERT_OK(s);
    ASSERT(memcmp(val, data, 2) == 0);

    MockFlash_DeInit();
}

TEST(read_your_writes)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Write, then re-write same byte before sync */
    uint8_t d1 = 0xAA;
    uint8_t d2 = 0xBB;
    uint8_t val;

    s = E3oF_Write(&inst, 0U, &d1, 1U);
    ASSERT_OK(s);
    s = E3oF_Write(&inst, 0U, &d2, 1U);
    ASSERT_OK(s);

    /* Read-your-writes: should see the second write */
    s = E3oF_Read(&inst, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, d2);

    MockFlash_DeInit();
}

TEST(invalid_virtaddr)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;
    uint8_t       val[3] = {0};

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Byte index 0 is valid at the public API. */
    s = E3oF_Write(&inst, 0U, val, 1U);
    ASSERT_OK(s);

    /* 0xFFFF is outside the configured EEPROM space. */
    s = E3oF_Write(&inst, 0xFFFFU, val, 1U);
    ASSERT_EQ(s, EE_INVALID_VIRTUALADDRESS);

    /* Zero-length access */
    s = E3oF_Write(&inst, 0U, val, 0U);
    ASSERT_EQ(s, EE_INVALID_VIRTUALADDRESS);

    /* Range crosses the configured EEPROM byte capacity */
    s = E3oF_Read(&inst, E3OF_TEST_DEFAULT_EEPROM_SIZE - 1U, val, 2U);
    ASSERT_EQ(s, EE_INVALID_VIRTUALADDRESS);

    s = E3oF_Write(&inst, E3OF_TEST_DEFAULT_EEPROM_SIZE, val, 1U);
    ASSERT_EQ(s, EE_INVALID_VIRTUALADDRESS);

    /* Undefined byte address */
    s = E3oF_Read(&inst, 0x00FFU, val, 1U);
    ASSERT_EQ(s, EE_INVALID_VIRTUALADDRESS);

    MockFlash_DeInit();
}

TEST(large_eeprom_space_over_256_bytes)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_LARGE_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t data[12] = {
        0x30, 0x31, 0x32, 0x33, 0x34, 0x35,
        0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B
    };
    s = E3oF_Write(&inst, 300U, data, sizeof(data));
    ASSERT_OK(s);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    E3oF_Instance inst2;
    E3oF_TestStorage storage2;
    E3oF_TestStorage_Init(&storage2, NULL, PAGES_NUMBER, E3OF_TEST_LARGE_EEPROM_SIZE);

    s = E3oF_Init(&inst2, &storage2.config, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    uint8_t val[12] = {0};
    s = E3oF_Read(&inst2, 300U, val, sizeof(val));
    ASSERT_OK(s);
    ASSERT(memcmp(val, data, sizeof(data)) == 0);

    MockFlash_DeInit();
}
