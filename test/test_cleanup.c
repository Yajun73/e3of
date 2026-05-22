/**
 * @file    test_cleanup.c
 * @brief   Cleanup / page transfer tests.
 */

#include "e3of.h"
#include "e3of_conf_test.h"
#include "flash_interface_mock.h"
#include "test_framework.h"

/* ------------------------------------------------------------------- */

TEST(cleanup_transfer)
{
    E3oF_Instance inst;
    E3oF_TestStorage storage;
    EE_Status     s;
    uint8_t       val;

    const uint16_t elements_per_page =
        (uint16_t)((FLASH_PAGE_SIZE - 64U) / 16U);
    const uint16_t transfer_threshold =
        (uint16_t)((elements_per_page * PAGES_NUMBER) / 2U);

    MockFlash_Init();
    E3oF_TestStorage_Init(&storage, NULL, PAGES_NUMBER, E3OF_TEST_DEFAULT_EEPROM_SIZE);

    s = E3oF_Init(&inst, &storage.config, EE_FORCED_ERASE);
    ASSERT_OK(s);

    for (uint16_t i = 0U; i < transfer_threshold; i++) {
        uint8_t data = (uint8_t)(i & 0xFFU);

        s = E3oF_Write(&inst, 0U, &data, 1U);
        ASSERT_OK(s);
        s = E3oF_Sync(&inst);
        ASSERT_OK(s);
    }

    uint8_t latest = (uint8_t)(transfer_threshold & 0xFFU);

    s = E3oF_Write(&inst, 0U, &latest, 1U);
    ASSERT_OK(s);
    s = E3oF_Sync(&inst);
    ASSERT_EQ(s, EE_CLEANUP_REQUIRED);

    s = E3oF_CleanUp(&inst);
    ASSERT_OK(s);

    s = E3oF_Read(&inst, 0U, &val, 1U);
    ASSERT_OK(s);
    ASSERT_EQ(val, latest);

    MockFlash_DeInit();
}
