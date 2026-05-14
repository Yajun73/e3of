/**
 * @file    flash_interface_h5.c
 * @brief   Flash interface implementation for STM32H563 (128-bit main Flash).
 *
 * Uses the STM32H5 HAL for all Flash operations except ECCD recovery
 * (which must be NMI-safe and uses direct register access).
 *
 * Prerequisites:
 *   - MPU configured to mark EEPROM sectors as non-cacheable.
 *   - ICACHE enabled (the MPU exclusion prevents cache coherency issues).
 *   - Dual-bank 64-bit mode (FLASH_OPTR_DBANK = 1).
 *   - HAL_FLASH_Unlock() called before any EEPROM operation.
 */

#include "flash_interface.h"
#include "e3of_conf_h5.h"

/* STM32H5 HAL includes — paths depend on integrator's HAL layout */
#include "stm32h5xx_hal.h"

/* --------------------------------------------------------------------------
 *  Hardware constants
 *  -------------------------------------------------------------------------- */

/* STM32H563 bank base addresses */
#define FLASH_BANK1_BASE    0x08000000UL
#define FLASH_BANK2_BASE    0x08100000UL
#define FLASH_BANK_SIZE_H5  0x00100000UL  /* 1 MB per bank */

/* Sector size on STM32H5 (main Flash, non-EDATA) */
#define FLASH_SECTOR_SIZE   0x2000U  /* 8 KB */

/* Sector offset base — sectors in bank 2 are numbered starting at 128 */
#define SECTOR_OFFSET_BANK2 128U

/* --------------------------------------------------------------------------
 *  Sector offsets (from config)
 *  -------------------------------------------------------------------------- */

static const uint32_t sector_offsets[PAGES_NUMBER] = EEPROM_SECTOR_OFFSETS;

/* --------------------------------------------------------------------------
 *  Bank detection
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Determine which bank the firmware is executing from.
 *
 * Checks the SWAP_BANK bit in FLASH option status register.  If banks are
 * swapped, the logical mapping is inverted: Bank 2 appears at 0x08000000
 * and Bank 1 at 0x08100000.
 */
uint32_t FI_DetectActiveBankBase(void)
{
    if ((FLASH->OPTSR_CUR & FLASH_OPTSR_SWAP_BANK) != 0U) {
        /* Banks are swapped: Bank 2 is at 0x08000000 */
        return FLASH_BANK2_BASE;
    }
    return FLASH_BANK1_BASE;
}

uint32_t FI_DetectInactiveBankBase(void)
{
    uint32_t active = FI_DetectActiveBankBase();
    return (active == FLASH_BANK1_BASE) ? FLASH_BANK2_BASE : FLASH_BANK1_BASE;
}

/* --------------------------------------------------------------------------
 *  Sector address resolution
 *  -------------------------------------------------------------------------- */

void FI_ResolveSectorAddresses(uint32_t inactive_bank_base, uint32_t* addresses)
{
    for (uint8_t i = 0U; i < PAGES_NUMBER; i++) {
        addresses[i] = inactive_bank_base + sector_offsets[i];
    }
}

uint32_t FI_MirrorSectorAddress(uint8_t page_index)
{
    uint32_t active_bank = FI_DetectActiveBankBase();
    return active_bank + sector_offsets[page_index];
}

/* --------------------------------------------------------------------------
 *  Flash program — 128-bit quad-word
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Program a 128-bit quad-word into Flash.
 *
 * For EE_SET_PAGE writes, the first 64-bit half is duplicated into the
 * second half so the full 128-bit line carries the page-header marker.
 * This matches the get_page_state() logic which reads only the first
 * 64 bits of each header slot.
 */
EE_Status FI_WriteDoubleWord(uint32_t Address, uint64_t* Data, EE_Write_type WriteType)
{
    HAL_StatusTypeDef hal_status;
    uint64_t          flash_word[2];

    if (WriteType == EE_SET_PAGE) {
        flash_word[0] = Data[0];
        flash_word[1] = Data[0];  /* duplicate for header marker */
    } else {
        flash_word[0] = Data[0];
        flash_word[1] = Data[1];
    }

    hal_status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_QUADWORD,
                                   Address,
                                   (uint32_t)(uintptr_t)flash_word);

    if (hal_status != HAL_OK) {
        return EE_WRITE_ERROR;
    }
    return EE_OK;
}

/* --------------------------------------------------------------------------
 *  Page erase
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Convert a page index to a Flash sector number.
 *
 * On STM32H5 in dual-bank mode, each bank has ~128 sectors (0..127).
 * Sectors in Bank 2 are numbered 128 + physical_sector_index.
 */
static uint32_t page_to_sector(uint32_t page)
{
    /* The page address tells us which bank */
    const uint32_t* addrs = NULL; /* resolved at first call */
    static uint32_t resolved[PAGES_NUMBER];
    static bool     resolved_init = false;

    if (!resolved_init) {
        uint32_t inactive = FI_DetectInactiveBankBase();
        FI_ResolveSectorAddresses(inactive, resolved);
        resolved_init = true;
    }

    uint32_t addr    = resolved[page];
    uint32_t bank_base = (addr >= FLASH_BANK2_BASE) ? FLASH_BANK2_BASE : FLASH_BANK1_BASE;
    uint32_t offset  = addr - bank_base;
    uint32_t sector  = offset / FLASH_SECTOR_SIZE;

    if (bank_base == FLASH_BANK2_BASE) {
        sector += SECTOR_OFFSET_BANK2;
    }

    return sector;
}

EE_Status FI_PageErase(uint32_t Page, uint16_t NbPages)
{
    FLASH_EraseInitTypeDef erase_init;
    uint32_t               sector_error = 0U;
    HAL_StatusTypeDef      hal_status;

    erase_init.TypeErase   = FLASH_TYPEERASE_SECTORS;
    erase_init.Banks       = FLASH_BANK_BOTH;  /* HAL resolves the correct bank */
    erase_init.Sector      = page_to_sector(Page);
    erase_init.NbSectors   = NbPages;

    hal_status = HAL_FLASHEx_Erase(&erase_init, &sector_error);

    if (hal_status != HAL_OK) {
        return EE_ERASE_ERROR;
    }
    return EE_OK;
}

EE_Status FI_PageErase_IT(uint32_t Page, uint16_t NbPages)
{
    FLASH_EraseInitTypeDef erase_init;
    HAL_StatusTypeDef      hal_status;

    erase_init.TypeErase   = FLASH_TYPEERASE_SECTORS;
    erase_init.Banks       = FLASH_BANK_BOTH;
    erase_init.Sector      = page_to_sector(Page);
    erase_init.NbSectors   = NbPages;

    hal_status = HAL_FLASHEx_Erase_IT(&erase_init);

    if (hal_status != HAL_OK) {
        return EE_ERASE_ERROR;
    }
    return EE_OK;
}

/* --------------------------------------------------------------------------
 *  ECCD recovery — NMI-safe, no HAL calls
 *  -------------------------------------------------------------------------- */

EE_Status FI_DeleteCorruptedFlashAddress(uint32_t Address)
{
    /* Wait for any ongoing Flash operation to complete */
    while (__HAL_FLASH_GET_FLAG(FLASH_FLAG_BSY) != 0U) {}

    /* Clear all error flags */
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP    |
                           FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGSERR |
                           FLASH_FLAG_STRBERR |
                           FLASH_FLAG_INCERR);

    /* Enable programming */
    SET_BIT(FLASH->CR, FLASH_CR_PG);

    /* Direct register write — defeats any caching */
    *(__IO uint64_t*)(Address)       = 0ULL;
    *(__IO uint64_t*)(Address + 8U)  = 0ULL;

    /* Wait for completion */
    while (__HAL_FLASH_GET_FLAG(FLASH_FLAG_BSY) != 0U) {}

    /* Check for errors */
    if (__HAL_FLASH_GET_FLAG(FLASH_FLAG_WRPERR  |
                             FLASH_FLAG_PGSERR  |
                             FLASH_FLAG_STRBERR |
                             FLASH_FLAG_INCERR) != 0U) {
        CLEAR_BIT(FLASH->CR, FLASH_CR_PG);
        return EE_DELETE_ERROR;
    }

    /* Clear EOP flag */
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP);

    /* Disable programming */
    CLEAR_BIT(FLASH->CR, FLASH_CR_PG);

    /* Clear ECCD flag */
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ECCD);

    return EE_OK;
}

/* --------------------------------------------------------------------------
 *  Bank configuration check
 *  -------------------------------------------------------------------------- */

EE_Status FI_CheckBankConfig(void)
{
    FLASH_OBProgramInitTypeDef ob_cfg;

    ob_cfg.WRPArea = 0xFFU; /* not requesting WRP — required before OBGetConfig */
    HAL_FLASHEx_OBGetConfig(&ob_cfg);

    /* Verify dual-bank 64-bit mode (DBANK bit set) */
    if ((ob_cfg.USERConfig & OB_DBANK_64_BITS) != 0U) {
        return EE_OK;
    }

    return EE_INVALID_BANK_CFG;
}

void FI_ReadElement(uint32_t Address, uint8_t* buffer, uint16_t size)
{
    /* Flash is memory-mapped — direct read */
    const uint8_t* src = (const uint8_t*)(uintptr_t)Address;
    for (uint16_t i = 0U; i < size; i++) {
        buffer[i] = src[i];
    }
}

/* --------------------------------------------------------------------------
 *  Cache maintenance
 *  -------------------------------------------------------------------------- */

void FI_CacheFlush(void)
{
    /* EEPROM Flash region is configured as non-cacheable via MPU.
     * No cache flush needed on STM32H5 (ICACHE only, no D-CACHE). */
}
