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
    EE_Status     s;

    MockFlash_Init();

    /* Write and sync some data */
    s = E3oF_Init(&inst, EE_FORCED_ERASE);
    ASSERT_OK(s);

    uint8_t d1[4] = {0xCA, 0xFE, 0xBA, 0xBE};
    s = E3oF_Write(&inst, 0x0001, d1, 4);
    ASSERT_OK(s);
    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    /* Simulate power-loss: re-init and verify synced data survives */
    E3oF_Instance inst2;
    s = E3oF_Init(&inst2, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    uint8_t val[4];
    s = E3oF_Read(&inst2, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(memcmp(val, d1, 4) == 0);

    /* Un-synced write should be lost on re-init */
    uint8_t d2[4] = {0xDE, 0xAD, 0xBE, 0xEF};
    s = E3oF_Write(&inst2, 0x0001, d2, 4);
    ASSERT_OK(s);

    /* Re-init without sync — shadow RAM lost */
    E3oF_Instance inst3;
    s = E3oF_Init(&inst3, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    s = E3oF_Read(&inst3, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(memcmp(val, d1, 4) == 0); /* Old committed value, not d2 */

    MockFlash_DeInit();
}
