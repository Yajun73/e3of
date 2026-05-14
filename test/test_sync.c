/**
 * @file    test_sync.c
 * @brief   Sync tests — commit, coalescing, pending writes.
 */

#include "e3of.h"
#include "e3of_conf_test.h"
#include "flash_interface_mock.h"
#include "test_framework.h"

/* ------------------------------------------------------------------- */

TEST(sync_commits)
{
    E3oF_Instance inst;
    EE_Status     s;

    MockFlash_Init();
    s = E3oF_Init(&inst, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Write and sync */
    uint8_t data[4] = {0xDE, 0xAD, 0xBE, 0xEF};
    s = E3oF_Write(&inst, 0x0001, data, 4);
    ASSERT_OK(s);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    /* After sync, no pending writes */
    ASSERT_EQ(E3oF_PendingWrites(&inst), 0);

    /* Re-init (conditional) and verify data survives */
    E3oF_Instance inst2;
    s = E3oF_Init(&inst2, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    uint8_t val[4];
    s = E3oF_Read(&inst2, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(memcmp(val, data, 4) == 0);

    MockFlash_DeInit();
}

TEST(sync_coalescing)
{
    E3oF_Instance inst;
    EE_Status     s;

    MockFlash_Init();
    s = E3oF_Init(&inst, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Write 5 times, sync once — only 1 Flash element consumed */
    for (int i = 0; i < 5; i++) {
        uint8_t val[4];
        val[0] = (uint8_t)i;
        val[1] = 0;
        val[2] = 0;
        val[3] = 0;
        s = E3oF_Write(&inst, 0x0001, val, 4);
        ASSERT_OK(s);
    }

    ASSERT_EQ(E3oF_PendingWrites(&inst), 1); /* only one variable dirty */

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    /* Should see only the last value */
    uint8_t val[4];
    s = E3oF_Read(&inst, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(val[0] == 4 && val[1] == 0 && val[2] == 0 && val[3] == 0);

    MockFlash_DeInit();
}

TEST(pending_writes)
{
    E3oF_Instance inst;
    EE_Status     s;

    MockFlash_Init();
    s = E3oF_Init(&inst, EE_FORCED_ERASE);
    ASSERT_OK(s);

    ASSERT_EQ(E3oF_PendingWrites(&inst), 0);

    uint8_t d = 0x42;
    s = E3oF_Write(&inst, 0x0003, &d, 1);
    ASSERT_OK(s);
    ASSERT_EQ(E3oF_PendingWrites(&inst), 1);

    uint8_t d2[2] = {0x01, 0x02};
    s = E3oF_Write(&inst, 0x0002, d2, 2);
    ASSERT_OK(s);
    ASSERT_EQ(E3oF_PendingWrites(&inst), 2);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);
    ASSERT_EQ(E3oF_PendingWrites(&inst), 0);

    MockFlash_DeInit();
}
