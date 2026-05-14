/**
 * @file    flash_interface_mock.c
 * @brief   RAM-backed mock Flash implementation for PC testing.
 *
 * Allocates RAM buffers to emulate Flash pages.  Supports dual-bank
 * operation by storing up to 2 × PAGES_NUMBER page mappings so that both
 * the inactive and active bank sector addresses can be read/written
 * simultaneously (needed for bank-swap tests).
 */

#include "flash_interface.h"
#include "e3of_conf_test.h"
#include <string.h>
#include <stdlib.h>

/* --------------------------------------------------------------------------
 *  Mock internal state
 *  -------------------------------------------------------------------------- */

/* Each stored page has a physical base address and a RAM buffer. */
typedef struct {
    uint32_t base_addr;
    uint8_t* buffer;
} mock_page_t;

#define MOCK_MAX_PAGES  (PAGES_NUMBER * 2U)  /* room for both banks */

static mock_page_t mock_pages[MOCK_MAX_PAGES];
static uint8_t     mock_page_count = 0U;

static uint32_t mock_active_bank_base   = 0U;
static uint32_t mock_inactive_bank_base = 0U;

static const uint32_t sector_offsets[PAGES_NUMBER] = EEPROM_SECTOR_OFFSETS;

/* --------------------------------------------------------------------------
 *  Page lookup / allocation
 *  -------------------------------------------------------------------------- */

static int find_page_index(uint32_t address)
{
    for (int i = 0; i < mock_page_count; i++) {
        if (address >= mock_pages[i].base_addr &&
            address < mock_pages[i].base_addr + FLASH_PAGE_SIZE) {
            return i;
        }
    }
    return -1;
}

static int ensure_page(uint32_t base_addr)
{
    int idx = find_page_index(base_addr);
    if (idx >= 0) return idx; /* already exists */

    /* Allocate a new page */
    if (mock_page_count >= MOCK_MAX_PAGES) return -1;

    idx = mock_page_count++;
    mock_pages[idx].base_addr = base_addr;
    mock_pages[idx].buffer    = (uint8_t*)malloc(FLASH_PAGE_SIZE);
    memset(mock_pages[idx].buffer, 0xFF, FLASH_PAGE_SIZE);
    return idx;
}

/* --------------------------------------------------------------------------
 *  Test helpers
 *  -------------------------------------------------------------------------- */

void MockFlash_Init(void)
{
    mock_page_count = 0U;
    memset(mock_pages, 0, sizeof(mock_pages));
}

void MockFlash_DeInit(void)
{
    for (int i = 0; i < mock_page_count; i++) {
        free(mock_pages[i].buffer);
        mock_pages[i].buffer = NULL;
    }
    mock_page_count = 0U;
}

void MockFlash_InjectFault(uint32_t address)
{
    int idx = find_page_index(address);
    if (idx < 0) return;
    uint32_t offset = address - mock_pages[idx].base_addr;
    mock_pages[idx].buffer[offset] ^= 0x01U;
}

void MockFlash_SetBankBases(uint32_t active, uint32_t inactive)
{
    mock_active_bank_base   = active;
    mock_inactive_bank_base = inactive;
}

/* --------------------------------------------------------------------------
 *  Flash interface implementation
 *  -------------------------------------------------------------------------- */

uint32_t FI_DetectActiveBankBase(void)
{
    return mock_active_bank_base;
}

uint32_t FI_DetectInactiveBankBase(void)
{
    return mock_inactive_bank_base;
}

void FI_ResolveSectorAddresses(uint32_t inactive_bank_base, uint32_t* addresses)
{
    for (uint8_t i = 0U; i < PAGES_NUMBER; i++) {
        addresses[i] = inactive_bank_base + sector_offsets[i];
        ensure_page(addresses[i]);
    }
}

uint32_t FI_MirrorSectorAddress(uint8_t page_index)
{
    uint32_t addr = mock_active_bank_base + sector_offsets[page_index];
    ensure_page(addr);
    return addr;
}

void FI_ReadElement(uint32_t Address, uint8_t* buffer, uint16_t size)
{
    int idx = find_page_index(Address);
    if (idx < 0) {
        memset(buffer, 0xFF, size);
        return;
    }
    uint32_t offset = Address - mock_pages[idx].base_addr;
    if (offset + size > FLASH_PAGE_SIZE) {
        memset(buffer, 0xFF, size);
        return;
    }
    memcpy(buffer, &mock_pages[idx].buffer[offset], size);
}

EE_Status FI_WriteDoubleWord(uint32_t Address, uint64_t* Data, EE_Write_type WriteType)
{
    /* Auto-create page if needed (for mirror writes during swap) */
    int idx = find_page_index(Address);
    if (idx < 0) {
        /* Try to infer the base address from the address */
        uint32_t base = Address & ~(FLASH_PAGE_SIZE - 1U);
        idx = ensure_page(base);
    }
    if (idx < 0) return EE_WRITE_ERROR;

    uint32_t offset = Address - mock_pages[idx].base_addr;
    uint8_t* dst    = &mock_pages[idx].buffer[offset];
    uint8_t* src    = (uint8_t*)Data;

    if (WriteType == EE_SET_PAGE) {
        uint64_t val = Data[0];
        memcpy(dst,      &val, 8U);
        memcpy(dst + 8U, &val, 8U);
    } else {
        memcpy(dst, src, 16U);
    }

    return EE_OK;
}

EE_Status FI_PageErase(uint32_t Page, uint16_t NbPages)
{
    /* Page is logical page index.  Re-resolve what its address is. */
    for (uint16_t i = 0U; i < NbPages; i++) {
        uint32_t addr = mock_inactive_bank_base + sector_offsets[Page + i];
        int idx = find_page_index(addr);
        if (idx >= 0) {
            memset(mock_pages[idx].buffer, 0xFF, FLASH_PAGE_SIZE);
        }
        /* If page doesn't exist yet, no-op — it's already "erased" */
    }
    return EE_OK;
}

EE_Status FI_PageErase_IT(uint32_t Page, uint16_t NbPages)
{
    return FI_PageErase(Page, NbPages);
}

EE_Status FI_DeleteCorruptedFlashAddress(uint32_t Address)
{
    int idx = find_page_index(Address);
    if (idx < 0) return EE_DELETE_ERROR;
    uint32_t offset = Address - mock_pages[idx].base_addr;
    memset(&mock_pages[idx].buffer[offset], 0x00U, 16U);
    return EE_OK;
}

EE_Status FI_CheckBankConfig(void)
{
    return EE_OK;
}

void FI_CacheFlush(void)
{
    /* No cache in mock */
}
