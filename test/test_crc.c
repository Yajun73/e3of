/**
 * @file    test_crc.c
 * @brief   CRC-16-ARC verification against known vectors.
 */

#include "e3of_crc.h"
#include "test_framework.h"

/* ------------------------------------------------------------------- */

TEST(crc_known_vectors)
{
    /* CRC-16-ARC of empty string should be 0x0000 */
    uint16_t crc = E3oF_CRC16_Compute((const uint8_t*)"", 0);
    ASSERT_EQ(crc, 0x0000U);

    /* CRC-16-ARC of "123456789" (standard check value = 0xBB3D) */
    crc = E3oF_CRC16_Compute((const uint8_t*)"123456789", 9);
    ASSERT_EQ(crc, 0xBB3DU);

    /* CRC of {0x00} */
    uint8_t byte_zero = 0x00U;
    crc = E3oF_CRC16_Compute(&byte_zero, 1);
    ASSERT_EQ(crc, 0x0000U);

    /* Element CRC round-trip: build element, compute CRC, store it,
     * then verify by re-computing (with CRC field zeroed) and comparing. */
    uint8_t element[16];
    memset(element, 0x00, 16);
    element[0] = 0x01U; /* VirtAddr = 1 */
    element[4] = 0x42U; /* data byte */

    /* Compute CRC (CRC field at bytes 2-3 is zero) */
    crc = E3oF_CRC16_Compute(element, 16U);
    ASSERT(crc != 0x0000U);

    /* Store CRC */
    element[2] = (uint8_t)(crc & 0xFFU);
    element[3] = (uint8_t)(crc >> 8);

    /* Verify: recompute with CRC field zeroed, should match stored CRC */
    element[2] = 0x00U;
    element[3] = 0x00U;
    uint16_t recomputed = E3oF_CRC16_Compute(element, 16U);
    ASSERT_EQ(recomputed, crc);
}
