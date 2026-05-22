/**
 * @file    test_bankswap.c
 * @brief   Firmware image swap tests.
 */

#include "e3of.h"
#include "e3of_conf_test.h"
#include "flash_interface_mock.h"
#include "test_framework.h"

/* ------------------------------------------------------------------- */

TEST(bank_swap)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_SetBankBases(0x08000000UL, 0x08100000UL);
    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);
    ASSERT(!E3oF_WasSwapped(&inst));

    uint8_t d1 = 0x12;
    s = E3oF_Write(&inst, 0U, &d1, 1U);
    ASSERT_OK(s);

    uint8_t d2 = 0xAB;
    s = E3oF_Write(&inst, 1U, &d2, 1U);
    ASSERT_OK(s);

    uint8_t d3 = 0x42;
    s = E3oF_Write(&inst, 2U, &d3, 1U);
    ASSERT_OK(s);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    s = E3oF_PrepareSwap(&inst);
    ASSERT_OK(s);

    MockFlash_SetBankBases(0x08100000UL, 0x08000000UL);

    E3oF_Instance inst2;
    E3oF_TestStorage storage2;
    E3oF_TestStorage_Init(&storage2, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst2, &storage2.config, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    ASSERT(E3oF_WasSwapped(&inst2));

    uint8_t val;
    s = E3oF_Read(&inst2, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, d1);

    uint8_t val2;
    s = E3oF_Read(&inst2, 1U, &val2, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val2, d2);

    uint8_t val3;
    s = E3oF_Read(&inst2, 2U, &val3, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val3, d3);

    MockFlash_DeInit();
}
