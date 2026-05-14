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
    EE_Status     s;

    /* Set up dual-bank simulation: Firmware in Bank A (0x08000000),
     * EEPROM in Bank B (0x08100000). */
    MockFlash_SetBankBases(0x08000000UL, 0x08100000UL);

    MockFlash_Init();

    /* Cold boot — EEPROM in Bank B */
    s = E3oF_Init(&inst, EE_FORCED_ERASE);
    ASSERT_OK(s);
    ASSERT(!E3oF_WasSwapped(&inst));

    /* Write and sync data */
    uint8_t d1[4] = {0x12, 0x34, 0x56, 0x78};
    s = E3oF_Write(&inst, 0x0001, d1, 4);
    ASSERT_OK(s);

    uint8_t d2[2] = {0xAB, 0xCD};
    s = E3oF_Write(&inst, 0x0002, d2, 2);
    ASSERT_OK(s);

    uint8_t d3 = 0x42;
    s = E3oF_Write(&inst, 0x0003, &d3, 1);
    ASSERT_OK(s);

    s = E3oF_Sync(&inst);
    ASSERT_OK(s);

    /* Prepare for bank swap */
    s = E3oF_PrepareSwap(&inst);
    ASSERT_OK(s);

    /* Simulate bank swap: firmware now in Bank B, EEPROM in Bank A */
    MockFlash_SetBankBases(0x08100000UL, 0x08000000UL);

    /* New firmware boots */
    E3oF_Instance inst2;
    s = E3oF_Init(&inst2, EE_CONDITIONAL_ERASE);
    ASSERT_OK(s);

    /* Should detect the swap */
    ASSERT(E3oF_WasSwapped(&inst2));

    /* All data should be intact */
    uint8_t val[4];
    s = E3oF_Read(&inst2, 0x0001, val, 4);
    ASSERT_OK(s);
    ASSERT(memcmp(val, d1, 4) == 0);

    uint8_t val2[2];
    s = E3oF_Read(&inst2, 0x0002, val2, 2);
    ASSERT_OK(s);
    ASSERT(memcmp(val2, d2, 2) == 0);

    uint8_t val3;
    s = E3oF_Read(&inst2, 0x0003, &val3, 1);
    ASSERT_OK(s);
    ASSERT_EQ(val3, d3);

    MockFlash_DeInit();
}
