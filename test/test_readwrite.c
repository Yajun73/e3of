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
    EE_Status     s;
    uint8_t       val[4];

    MockFlash_Init();
    s = E3oF_Init(&inst, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Write to variable 0x0001 (4 bytes) */
    uint8_t data[4] = {0x11, 0x22, 0x33, 0x44};
    s = E3oF_Write(&inst, 0x0001, data, 4);
    ASSERT_OK(s);

    /* Read should return shadow RAM value (even before sync) */
    s = E3oF_Read(&inst, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(memcmp(val, data, 4) == 0);

    /* Read never-written variable should return EE_NO_DATA */
    s = E3oF_Read(&inst, 0x0002, val, 2);
    ASSERT_EQ(s, EE_NO_DATA);

    MockFlash_DeInit();
}

TEST(read_your_writes)
{
    E3oF_Instance inst;
    EE_Status     s;

    MockFlash_Init();
    s = E3oF_Init(&inst, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Write, then re-write same variable before sync */
    uint8_t d1[4] = {0xAA, 0xAA, 0xAA, 0xAA};
    uint8_t d2[4] = {0xBB, 0xBB, 0xBB, 0xBB};
    uint8_t val[4];

    s = E3oF_Write(&inst, 0x0001, d1, 4);
    ASSERT_OK(s);
    s = E3oF_Write(&inst, 0x0001, d2, 4);
    ASSERT_OK(s);

    /* Read-your-writes: should see the second write */
    s = E3oF_Read(&inst, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(memcmp(val, d2, 4) == 0);

    MockFlash_DeInit();
}

TEST(invalid_virtaddr)
{
    E3oF_Instance inst;
    EE_Status     s;
    uint8_t       val[4];

    MockFlash_Init();
    s = E3oF_Init(&inst, EE_FORCED_ERASE);
    ASSERT_OK(s);

    /* Reserved address 0x0000 */
    s = E3oF_Read(&inst, 0x0000, val, 4);
    ASSERT_EQ(s, EE_INVALID_VIRTUALADDRESS);

    /* Reserved address 0xFFFF */
    s = E3oF_Write(&inst, 0xFFFF, val, 4);
    ASSERT_EQ(s, EE_INVALID_VIRTUALADDRESS);

    /* Undefined variable */
    s = E3oF_Read(&inst, 0x00FF, val, 2);
    ASSERT_EQ(s, EE_INVALID_VIRTUALADDRESS);

    MockFlash_DeInit();
}
