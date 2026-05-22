/**
 * @file    test_powerloss.c
 * @brief   Power-loss resilience tests.
 */

#include "e3of.h"
#include "e3of_conf_test.h"
#include "flash_interface_mock.h"
#include "test_framework.h"

/* ------------------------------------------------------------------- */

TEST(powerloss_recovery)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t d1 = 0xCA;
    s = E3oF_Write(&inst, 0U, &d1, 1U);
    ASSERT_OK(s);
    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    E3oF_Instance inst2;
    E3oF_TestStorage storage2;
    E3oF_TestStorage_Init(&storage2, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst2, &storage2.config, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    uint8_t val;
    s = E3oF_Read(&inst2, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, d1);

    uint8_t d2 = 0xDE;
    s = E3oF_Write(&inst2, 0U, &d2, 1U);
    ASSERT_OK(s);

    E3oF_Instance inst3;
    E3oF_TestStorage storage3;
    E3oF_TestStorage_Init(&storage3, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst3, &storage3.config, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    s = E3oF_Read(&inst3, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, d1);

    MockFlash_DeInit();
}
