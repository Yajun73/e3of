/**
 * @file    e3of.h
 * @brief   E3oF public API — EEPROM Emulator on FLASH.
 *
 * All functions are reentrant across different instances.  A single instance
 * must not be accessed concurrently by multiple threads / tasks.
 *
 * Typical usage:
 *
 *     E3oF_Instance g_eeprom;
 *     uint8_t shadow[36];
 *     uint8_t dirty[E3OF_WRITTEN_FLAGS_SIZE(sizeof(shadow))];
 *     const uint32_t sectors[] = { 0x0F0000UL, 0x0F2000UL };
 *     E3oF_Config cfg = {
 *         sectors, 2U,
 *         shadow, sizeof(shadow),
 *         dirty
 *     };
 *
 *     void init(void) {
 *         E3oF_Init(&g_eeprom, &cfg, EE_FORCED_ERASE);
 *     }
 *
 *     void task_write(void) {
 *         uint8_t bytes[2] = {42, 43};
 *         E3oF_Write(&g_eeprom, 0U, bytes, 2U);
 *     }
 *
 *     void task_sync(void) {
 *         EE_Status s = E3oF_Sync(&g_eeprom);
 *         if ((s & EE_STATUSMASK_CLEANUP) == EE_CLEANUP_REQUIRED) {
 *             E3oF_CleanUp(&g_eeprom);
 *         }
 *     }
 */

#ifndef E3OF_H
#define E3OF_H

#include "e3of_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------------
 *  Instance lifecycle
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Initialize an E3oF instance.
 * @param  inst       Pointer to caller-allocated instance.
 * @param  config     Sector offsets, shadow RAM, and dirty flags.
 * @param  eraseType  EE_FORCED_ERASE for cold boot (erases all pages),
 *                    EE_CONDITIONAL_ERASE for standby wake-up (preserves
 *                    committed data).
 * @return EE_OK on success, or an error code.
 * @note   Must be called once before any other API on this instance.
 *
 * On cold boot (EE_FORCED_ERASE) all pages are erased and a fresh ACTIVE
 * page is created at logical page 0.
 *
 * On standby wake-up (EE_CONDITIONAL_ERASE) the function scans existing
 * pages, finds the current ACTIVE page, restores the write pointer, and
 * populates shadow RAM from the latest committed Flash elements.
 */
EE_Status E3oF_Init(E3oF_Instance* inst,
                    const E3oF_Config* config,
                    EE_Erase_type eraseType);

/**
 * @brief  Format (erase) all pages, discarding all data.
 * @param  inst       Instance pointer.
 * @param  eraseType  EE_FORCED_ERASE or EE_CONDITIONAL_ERASE.
 * @return EE_OK on success.
 * @note   After formatting, page 0 becomes the ACTIVE page and shadow RAM
 *         is cleared.  All previously committed data is lost.
 */
EE_Status E3oF_Format(E3oF_Instance* inst, EE_Erase_type eraseType);

/* --------------------------------------------------------------------------
 *  Read / Write
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Read one or more bytes from the virtual EEPROM space.
 * @param  inst      Instance pointer.
 * @param  virtAddr  Zero-based start byte index (0..config->shadow_ram_size-1).
 * @param  data      [out] Buffer to receive @p size bytes.
 * @param  size      Number of consecutive bytes to read.
 * @retval EE_OK                      Bytes copied to @p data.
 * @retval EE_INVALID_VIRTUALADDRESS  Range is empty or crosses the configured size.
 *
 * Values are copied from shadow RAM only.  E3oF_Init() restores shadow RAM
 * from the latest committed Flash elements, and E3oF_Write() updates it
 * directly.  This keeps foreground reads isolated from Flash access.
 */
EE_Status E3oF_Read(E3oF_Instance* inst, uint16_t virtAddr, uint8_t* data, uint16_t size);

/**
 * @brief  Write one or more bytes to the virtual EEPROM space.
 * @param  inst      Instance pointer.
 * @param  virtAddr  Zero-based start byte index (0..config->shadow_ram_size-1).
 * @param  data      Pointer to @p size bytes.
 * @param  size      Number of consecutive bytes to write.
 * @retval EE_OK                      Bytes buffered in shadow RAM.
 * @retval EE_INVALID_VIRTUALADDRESS  Range is empty or crosses the configured size.
 *
 * @note   This writes to shadow RAM and sets the written flag.  It does
 *         **not** access Flash.  Call E3oF_Sync() to commit to Flash.
 *         Multiple writes to the same byte between syncs are coalesced;
 *         only the last value is committed.
 */
EE_Status E3oF_Write(E3oF_Instance* inst, uint16_t virtAddr, const uint8_t* data, uint16_t size);

/* --------------------------------------------------------------------------
 *  Background sync
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Commit all dirty shadow RAM entries to Flash.
 * @param  inst  Instance pointer.
 * @return EE_OK, EE_CLEANUP_REQUIRED, or an error code.
 *
 * For each 12-byte EEPROM block with any written flag set, one 16-byte element is
 * programmed to the current ACTIVE page in the **inactive** Flash bank.
 *
 * If the element threshold (NB_MAX_WRITTEN_ELEMENTS) is reached, an
 * internal page transfer is triggered and EE_CLEANUP_REQUIRED is returned.
 * The caller should then invoke E3oF_CleanUp() or E3oF_CleanUp_IT().
 *
 * @note   This function is synchronous and may take ~90 µs per dirty
 *         12-byte block (Flash quad-word program time on STM32H5).  Do not
 *         call from an ISR.
 */
EE_Status E3oF_Sync(E3oF_Instance* inst);

/**
 * @brief  Query the number of EEPROM bytes with pending (un-synced) writes.
 * @param  inst  Instance pointer.
 * @return Count of byte addresses whose written flag is set.
 */
uint16_t E3oF_PendingWrites(E3oF_Instance* inst);

/* --------------------------------------------------------------------------
 *  Cleanup (page transfer + erase)
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Run page transfer and erase in polling mode.
 * @param  inst  Instance pointer.
 * @return EE_OK on success, or an error code.
 * @note   Blocks until all ERASING pages have been physically erased.
 *         Typical duration: 50–200 ms depending on page count.
 */
EE_Status E3oF_CleanUp(E3oF_Instance* inst);

/**
 * @brief  Start page transfer and erase in interrupt-driven mode.
 * @param  inst  Instance pointer.
 * @return EE_OK if the operation was started, or an error code.
 * @note   Completion is signalled via E3oF_EndOfCleanup_UserCallback().
 *         The caller must not call E3oF_CleanUp_IT again until the
 *         callback fires.
 */
EE_Status E3oF_CleanUp_IT(E3oF_Instance* inst);

/**
 * @brief  User callback invoked when an interrupt-driven cleanup completes.
 * @param  inst  Instance that finished cleanup.
 * @note   Weak symbol — the application provides the implementation.
 */
void E3oF_EndOfCleanup_UserCallback(E3oF_Instance* inst);

/* --------------------------------------------------------------------------
 *  Error recovery
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Delete (zero-out) a corrupted Flash address.
 * @param  inst     Instance pointer.
 * @param  address  The corrupted address.
 * @return EE_OK on success, or EE_DELETE_ERROR.
 * @note   Intended to be called from the NMI handler when the hardware
 *         reports an ECC double-bit error on a Flash read.
 */
EE_Status E3oF_DeleteCorruptedFlashAddress(E3oF_Instance* inst, uint32_t address);

/* --------------------------------------------------------------------------
 *  Firmware image switch
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Prepare for a firmware image switch (bank swap).
 * @param  inst  Instance pointer.
 * @return EE_OK on success, or an error code.
 *
 * Call this before the host initiates a bank swap.  This function:
 *   1. Calls E3oF_Sync() to commit all dirty shadow RAM to the inactive bank.
 *   2. Mirrors all committed elements to the **active** bank's EEPROM
 *      sectors so the incoming firmware finds its data ready.
 *   3. Writes a swap marker so the incoming firmware can detect the switch.
 *
 * After this returns EE_OK the host may safely swap banks.  The incoming
 * firmware calls E3oF_Init() with its config — it will detect the swap marker
 * and populate shadow RAM from the mirrored data.
 */
EE_Status E3oF_PrepareSwap(E3oF_Instance* inst);

/**
 * @brief  Query whether this instance was initialized after a firmware swap.
 * @param  inst  Instance pointer.
 * @return true if E3oF_Init() detected a swap marker from the other bank.
 * @note   Call after E3oF_Init() to determine if this boot follows a bank swap.
 */
bool E3oF_WasSwapped(E3oF_Instance* inst);

#ifdef __cplusplus
}
#endif

#endif /* E3OF_H */
