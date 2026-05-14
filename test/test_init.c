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
    EE_Status     s;

    MockFlash_Init();

    s = E3oF_Init(&inst, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* After forced erase, no variables should have data */
    uint8_t val[12];
    s = E3oF_Read(&inst, 0x0001, val, 4);
    ASSERT_EQ(s, EE_NO_DATA);

    MockFlash_DeInit();
}

TEST(init_conditional_erase)
{
    E3oF_Instance inst;
    EE_Status     s;

    MockFlash_Init();

    /* First boot: forced erase */
    s = E3oF_Init(&inst, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Write and sync data */
    uint8_t data[4] = {0xAA, 0xBB, 0xCC, 0xDD};
    s = E3oF_Write(&inst, 0x0001, data, 4);
    ASSERT_OK(s);
    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    /* Simulate standby wakeup: conditional erase should preserve data */
    E3oF_Instance inst2;
    s = E3oF_Init(&inst2, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    uint8_t val[4];
    s = E3oF_Read(&inst2, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(memcmp(val, data, 4) == 0);

    MockFlash_DeInit();
}
