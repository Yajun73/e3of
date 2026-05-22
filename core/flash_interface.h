/**
 * @file    flash_interface.h
 * @brief   Flash interface contract for the E3oF platform layer.
 *
 * Declares every Flash operation the E3oF core engine requires.
 * Each target platform (STM32H5, PC mock, etc.) provides its own
 * implementation of these functions.
 *
 * All addresses are **physical byte addresses** in the MCU address space.
 * The core engine resolves bank-relative sector offsets to absolute
 * addresses at init time via FI_ResolveSectorAddresses().
 */

#ifndef FLASH_INTERFACE_H
#define FLASH_INTERFACE_H

#include "e3of_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------------
 *  Bank detection
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Detect the Flash bank the firmware is executing from.
 * @return Base address of the active bank (e.g. 0x08000000 or 0x08100000).
 */
uint32_t FI_DetectActiveBankBase(void);

/**
 * @brief  Compute the inactive Flash bank base address.
 * @return Base address of the inactive bank.
 */
uint32_t FI_DetectInactiveBankBase(void);

/* --------------------------------------------------------------------------
 *  Sector address resolution
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Resolve runtime sector offsets into physical addresses.
 * @param  inactive_bank_base  Result from FI_DetectInactiveBankBase().
 * @param  sector_offsets      Bank-relative sector offsets.
 * @param  page_count          Number of offsets to resolve.
 * @param  addresses           [out] Array of physical addresses.
 */
void FI_ResolveSectorAddresses(uint32_t inactive_bank_base,
                               const uint32_t* sector_offsets,
                               uint8_t page_count,
                               uint32_t* addresses);

/**
 * @brief  Get the mirror address for a page in the active bank.
 * @param  active_bank_base  Result from FI_DetectActiveBankBase().
 * @param  sector_offset     Bank-relative sector offset.
 * @return Physical mirror address in the active bank.
 */
uint32_t FI_MirrorSectorAddress(uint32_t active_bank_base, uint32_t sector_offset);

/* --------------------------------------------------------------------------
 *  Flash program / erase
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Program a 128-bit quad-word into Flash.
 * @param  Address   Destination address (must be 128-bit / 16-byte aligned).
 * @param  Data      Pointer to two consecutive uint64_t values (16 bytes).
 * @param  WriteType One of EE_SIMPLE_WRITE, EE_TRANSFER, EE_SET_PAGE, or
 *                   EE_INIT_WRITE.  For EE_SET_PAGE the platform duplicates
 *                   Data[0] into both halves so the full 128-bit line carries
 *                   the page-header marker.
 * @return EE_OK on success, or EE_WRITE_ERROR.
 */
EE_Status FI_WriteDoubleWord(uint32_t Address, uint64_t* Data, EE_Write_type WriteType);

/**
 * @brief  Read bytes from Flash at the given address.
 * @param  Address  Source address in Flash.
 * @param  buffer   [out] Destination buffer.
 * @param  size     Number of bytes to read.
 * @note   On real hardware this is a direct memory read.  The mock
 *         implementation translates through its RAM backing store.
 */
void FI_ReadElement(uint32_t Address, uint8_t* buffer, uint16_t size);

/**
 * @brief  Erase one or more Flash pages (polling mode).
 * @param  PageAddress  Physical base address of the first page to erase.
 * @param  NbPages      Number of consecutive physical pages to erase.
 * @return EE_OK on success, or EE_ERASE_ERROR.
 */
EE_Status FI_PageErase(uint32_t PageAddress, uint16_t NbPages);

/**
 * @brief  Erase one or more Flash pages (interrupt-driven mode).
 * @param  PageAddress  Physical base address of the first page to erase.
 * @param  NbPages      Number of consecutive physical pages to erase.
 * @return EE_OK if the operation was started successfully, or EE_ERASE_ERROR.
 * @note   Completion is signalled through the platform's erase-complete
 *         callback, which should invoke E3oF_EndOfCleanup_UserCallback().
 */
EE_Status FI_PageErase_IT(uint32_t PageAddress, uint16_t NbPages);

/* --------------------------------------------------------------------------
 *  Error recovery
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Delete (zero-out) a corrupted Flash address.
 * @param  Address  The corrupted address to clear.
 * @return EE_OK on success, or EE_DELETE_ERROR.
 * @note   Must be callable from NMI context — no blocking, no HAL calls.
 */
EE_Status FI_DeleteCorruptedFlashAddress(uint32_t Address);

/* --------------------------------------------------------------------------
 *  Validation
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Validate that the Flash bank configuration is supported.
 * @return EE_OK if the configuration is valid, or EE_INVALID_BANK_CFG.
 * @note   For STM32H5 this checks that dual-bank 64-bit mode is active.
 */
EE_Status FI_CheckBankConfig(void);

/* --------------------------------------------------------------------------
 *  Cache maintenance
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Flush any CPU caches that cover the EEPROM Flash region.
 * @note   On STM32H5 this is a no-op — the MPU marks EEPROM sectors as
 *         non-cacheable.  On platforms with D-Cache it must clean/invalidate
 *         the affected lines.
 */
void FI_CacheFlush(void);

#ifdef __cplusplus
}
#endif

#endif /* FLASH_INTERFACE_H */
