/**
 * @file    flash_interface_mock.h
 * @brief   Test helpers for the mock Flash backend.
 */

#ifndef FLASH_INTERFACE_MOCK_H
#define FLASH_INTERFACE_MOCK_H

#include <stdint.h>

void MockFlash_Init(void);
void MockFlash_DeInit(void);
void MockFlash_InjectFault(uint32_t address);
void MockFlash_SetBankBases(uint32_t active, uint32_t inactive);

#endif /* FLASH_INTERFACE_MOCK_H */
