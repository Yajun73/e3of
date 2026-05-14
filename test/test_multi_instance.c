/**
 * @file    test_multi_instance.c
 * @brief   Multi-instance isolation tests.
 */

#include "e3of.h"
#include "e3of_conf_test.h"
#include "flash_interface_mock.h"
#include "test_framework.h"

/* ------------------------------------------------------------------- */

TEST(multi_instance_isolation)
{
    E3oF_Instance inst_a;
    E3oF_Instance inst_b;
    EE_Status     s;

    MockFlash_Init();

    s = E3oF_Init(&inst_a, EE_FORCED_ERASE);
    ASSERT_OK(s);

    s = E3oF_Init(&inst_b, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Write to instance A only */
    uint8_t da[4] = {0xAA, 0xAA, 0xAA, 0xAA};
    s = E3oF_Write(&inst_a, 0x0001, da, 4);
    ASSERT_OK(s);

    /* Instance B should not see A's shadow RAM write */
    ASSERT_EQ(E3oF_PendingWrites(&inst_b), 0);

    uint8_t val[4];
    s = E3oF_Read(&inst_b, 0x0001, val, 4);
    ASSERT_EQ(s, EE_NO_DATA); /* B has not written this variable */

    /* Instance A should see its own write */
    s = E3oF_Read(&inst_a, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(memcmp(val, da, 4) == 0);

    /* Write to instance B independently */
    uint8_t db[4] = {0xBB, 0xBB, 0xBB, 0xBB};
    s = E3oF_Write(&inst_b, 0x0001, db, 4);
    ASSERT_OK(s);

    /* Each sees its own value */
    s = E3oF_Read(&inst_a, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(memcmp(val, da, 4) == 0);

    s = E3oF_Read(&inst_b, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(memcmp(val, db, 4) == 0);

    MockFlash_DeInit();
}
