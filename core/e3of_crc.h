/**
 * @file    e3of_crc.h
 * @brief   Portable CRC-16-ARC declarations (internal header).
 */

#ifndef E3OF_CRC_H
#define E3OF_CRC_H

#include <stddef.h>
#include <stdint.h>

uint16_t E3oF_CRC16_Compute(const uint8_t* data, size_t len);

#endif /* E3OF_CRC_H */
