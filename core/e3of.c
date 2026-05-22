/**
 * @file    e3of.c
 * @brief   E3oF core engine — multi-instance EEPROM emulation on Flash.
 */

/* --- Includes ------------------------------------------------------------ */

#include "e3of.h"
#include "e3of_instance.h"
#include "e3of_crc.h"
#include "flash_interface.h"
#include <string.h>

/* --- Compile-time safety checks (PRD §4.6) ------------------------------ */

/* --- Derived constants (PRD §4.4, §4.5) --------------------------------- */

#define EE_ELEMENT_SIZE            16U
#define EE_ELEMENT_PAYLOAD_SIZE    12U
#define PAGE_HEADER_SIZE           (EE_ELEMENT_SIZE * 4U)   /* 64 bytes */
#define NB_MAX_ELEMENTS_BY_PAGE    ((FLASH_PAGE_SIZE - PAGE_HEADER_SIZE) / EE_ELEMENT_SIZE) /* 508 */

/* --- Compile-time safety checks (PRD §4.6) ------------------------------ */

_Static_assert(PAGES_NUMBER >= 2, "PAGES_NUMBER must be at least 2");
_Static_assert(PAGES_NUMBER <= E3OF_MAX_PAGES, "Default page count exceeds instance capacity");

/* Page state header markers */
#define PAGESTAT_MAGIC             0xAAAAAAAAAAAAAAAAULL
#define PAGESTAT_ERASED_VAL        0xFFFFFFFFFFFFFFFFULL

/* Reserved virtual addresses */
#define VIRTADDR_DATA_BASE          0x0001U
#define VIRTADDR_RESERVED_MAX       0xFFFFU
#define VIRTADDR_SWAP_MARKER        0xFFFEU  /* marks a firmware swap */

/* Sentinel for "page not found" */
#define EE_NO_PAGE_FOUND_VAL        0xFFU

/* --- Internal helpers: written flags ------------------------------------ */

static inline bool byte_is_written(const E3oF_Instance* inst, uint16_t byte_idx)
{
    return (inst->config->written_flags[byte_idx / 8U] &
            (uint8_t)(1U << (byte_idx % 8U))) != 0U;
}

static inline void byte_set_written(E3oF_Instance* inst, uint16_t byte_idx)
{
    inst->config->written_flags[byte_idx / 8U] |= (uint8_t)(1U << (byte_idx % 8U));
}

static inline void byte_clear_written(E3oF_Instance* inst, uint16_t byte_idx)
{
    inst->config->written_flags[byte_idx / 8U] &=
        (uint8_t)(~(uint8_t)(1U << (byte_idx % 8U)));
}

/* --- Internal helpers: page indexing ------------------------------------ */

static uint8_t prev_page(const E3oF_Instance* inst, uint8_t page)
{
    return (uint8_t)((page + inst->config->page_count - 1U) % inst->config->page_count);
}

static uint8_t next_page(const E3oF_Instance* inst, uint8_t page)
{
    return (uint8_t)((page + 1U) % inst->config->page_count);
}

static uint16_t max_written_elements(const E3oF_Config* config)
{
    return (uint16_t)((NB_MAX_ELEMENTS_BY_PAGE * config->page_count) / 2U);
}

static uint16_t eeprom_size(const E3oF_Config* config)
{
    return config->shadow_ram_size;
}

static uint16_t written_flag_bytes(const E3oF_Config* config)
{
    return E3OF_WRITTEN_FLAGS_SIZE(config->shadow_ram_size);
}

static uint16_t eeprom_block_count(const E3oF_Config* config)
{
    return (uint16_t)((eeprom_size(config) + EE_ELEMENT_PAYLOAD_SIZE - 1U) /
                      EE_ELEMENT_PAYLOAD_SIZE);
}

static uint16_t block_start_index(uint16_t block_idx)
{
    return (uint16_t)(block_idx * EE_ELEMENT_PAYLOAD_SIZE);
}

static uint8_t block_payload_size(const E3oF_Config* config, uint16_t block_idx)
{
    uint16_t start = block_start_index(block_idx);
    uint16_t remaining = (uint16_t)(eeprom_size(config) - start);

    return remaining >= EE_ELEMENT_PAYLOAD_SIZE ?
           EE_ELEMENT_PAYLOAD_SIZE :
           (uint8_t)remaining;
}

static uint16_t block_to_flash_id(uint16_t block_idx)
{
    return (uint16_t)(VIRTADDR_DATA_BASE + block_idx);
}

static bool block_has_written_bytes(const E3oF_Instance* inst, uint16_t block_idx)
{
    uint16_t start = block_start_index(block_idx);
    uint8_t len = block_payload_size(inst->config, block_idx);

    for (uint8_t i = 0U; i < len; i++) {
        if (byte_is_written(inst, (uint16_t)(start + i))) {
            return true;
        }
    }

    return false;
}

static void block_clear_written_bytes(E3oF_Instance* inst, uint16_t block_idx)
{
    uint16_t start = block_start_index(block_idx);
    uint8_t len = block_payload_size(inst->config, block_idx);

    for (uint8_t i = 0U; i < len; i++) {
        byte_clear_written(inst, (uint16_t)(start + i));
    }
}

static void block_from_shadow(const E3oF_Instance* inst,
                              uint16_t block_idx,
                              uint8_t data[EE_ELEMENT_PAYLOAD_SIZE])
{
    uint16_t start = block_start_index(block_idx);
    uint8_t len = block_payload_size(inst->config, block_idx);

    memset(data, 0, EE_ELEMENT_PAYLOAD_SIZE);
    memcpy(data, &inst->config->shadow_ram[start], len);
}

static EE_Status validate_config(const E3oF_Config* config)
{
    if (config == NULL || config->sector_offsets == NULL) {
        return EE_INVALID_CONFIG;
    }

    if (config->page_count < 2U || config->page_count > E3OF_MAX_PAGES) {
        return EE_INVALID_CONFIG;
    }

    if (config->shadow_ram == NULL ||
        config->shadow_ram_size < 1U ||
        config->written_flags == NULL ||
        eeprom_block_count(config) > max_written_elements(config)) {
        return EE_INVALID_CONFIG;
    }

    for (uint8_t page = 0U; page < config->page_count; page++) {
        if ((config->sector_offsets[page] % FLASH_PAGE_SIZE) != 0U) {
            return EE_INVALID_CONFIG;
        }
    }

    return EE_OK;
}

/* --- Internal helpers: element packing ---------------------------------- */

/**
 * @brief  Build a 16-byte Flash element from an EEPROM block value.
 * @param  virtAddr   Internal Flash element ID.
 * @param  data       EEPROM block data bytes.
 * @param  size       Payload size, up to 12 bytes.
 * @param  element    [out] 16-byte buffer.
 *
 * Layout (little-endian):
 *   element[0..1]  = VirtAddr (uint16_t)
 *   element[2..3]  = CRC-16    (set to 0x0000 here; caller fills later)
 *   element[4..15] = Data      (12 bytes)
 */
static void build_element(uint16_t virtAddr, const uint8_t* data, uint8_t size,
                          uint8_t element[16])
{
    memset(element, 0, 16U);

    /* VirtAddr at bytes 0-1 */
    element[0] = (uint8_t)(virtAddr & 0xFFU);
    element[1] = (uint8_t)((virtAddr >> 8) & 0xFFU);

    /* CRC at bytes 2-3 — caller fills with actual CRC, leave 0 for now */

    /* Data at bytes 4-15 */
    memcpy(&element[4], data, size);
}

/**
 * @brief  Compute and write the CRC into a pre-built element.
 */
static void fill_element_crc(uint8_t element[16])
{
    element[2] = 0x00U;
    element[3] = 0x00U;
    uint16_t crc = E3oF_CRC16_Compute(element, 16U);
    element[2] = (uint8_t)(crc & 0xFFU);
    element[3] = (uint8_t)((crc >> 8) & 0xFFU);
}

/**
 * @brief  Verify an element's CRC.
 * @return true if the stored CRC matches a fresh computation over the
 *         element data (with the CRC field zeroed).
 */
static bool verify_element_crc(const uint8_t element[16])
{
    uint8_t buf[16];
    memcpy(buf, element, 16U);
    buf[2] = 0x00U;
    buf[3] = 0x00U;
    uint16_t computed = E3oF_CRC16_Compute(buf, 16U);
    uint16_t stored   = (uint16_t)(element[2] | ((uint16_t)element[3] << 8));
    return computed == stored;
}

/**
 * @brief  Extract the virtual address from a raw element buffer.
 */
static uint16_t element_virtaddr(const uint8_t element[16])
{
    return (uint16_t)(element[0] | ((uint16_t)element[1] << 8));
}

/**
 * @brief  Check if an element is erased (all 0xFF).
 */
static bool element_is_erased(const uint8_t element[16])
{
    for (int i = 0; i < 16; i++) {
        if (element[i] != 0xFFU) return false;
    }
    return true;
}

/* --- Internal helpers: Flash read --------------------------------------- */

/**
 * @brief  Read a 16-byte element from Flash at the given address.
 * @note   Delegates to FI_ReadElement so the mock can translate through
 *         its RAM backing store.
 */
static void flash_read_element(uint32_t address, uint8_t element[16])
{
    FI_ReadElement(address, element, 16U);
}

/* --- Internal helpers: page state --------------------------------------- */

/**
 * @brief  Read the 4-slot page header and determine the page state.
 *
 * Each header slot is 16 bytes.  The state is encoded by which slot
 * contains the magic value 0xAAAAAAAAAAAAAAAA (duplicated into both
 * 64-bit halves by EE_SET_PAGE mode).
 *
 * Check order: slot 4 → ERASING, slot 3 → VALID, slot 2 → ACTIVE,
 *               slot 1 → RECEIVE, all erased → ERASED.
 */
static EE_State_type get_page_state(const E3oF_Instance* inst, uint8_t page)
{
    uint32_t page_addr = inst->sector_addrs[page];
    uint8_t  buf[16];
    uint64_t val;

    /* Slot 4 (offset 48) → ERASING */
    flash_read_element(page_addr + 48U, buf);
    memcpy(&val, buf, 8U);
    if (val == PAGESTAT_MAGIC) return STATE_PAGE_ERASING;

    /* Slot 3 (offset 32) → VALID */
    flash_read_element(page_addr + 32U, buf);
    memcpy(&val, buf, 8U);
    if (val == PAGESTAT_MAGIC) return STATE_PAGE_VALID;

    /* Slot 2 (offset 16) → ACTIVE */
    flash_read_element(page_addr + 16U, buf);
    memcpy(&val, buf, 8U);
    if (val == PAGESTAT_MAGIC) return STATE_PAGE_ACTIVE;

    /* Slot 1 (offset 0) → RECEIVE */
    flash_read_element(page_addr + 0U, buf);
    memcpy(&val, buf, 8U);
    if (val == PAGESTAT_MAGIC) return STATE_PAGE_RECEIVE;

    /* All erased → ERASED */
    return STATE_PAGE_ERASED;
}

/**
 * @brief  Set a page's state by writing the magic marker to the
 *         appropriate header slot.
 */
static EE_Status set_page_state(E3oF_Instance* inst, uint8_t page, EE_State_type state)
{
    uint32_t addr;
    uint64_t data[2];

    switch (state) {
    case STATE_PAGE_RECEIVE: addr = inst->sector_addrs[page] + 0U;  break;
    case STATE_PAGE_ACTIVE:  addr = inst->sector_addrs[page] + 16U; break;
    case STATE_PAGE_VALID:   addr = inst->sector_addrs[page] + 32U; break;
    case STATE_PAGE_ERASING: addr = inst->sector_addrs[page] + 48U; break;
    default: return EE_INVALID_PAGE;
    }

    data[0] = PAGESTAT_MAGIC;
    data[1] = PAGESTAT_MAGIC;
    return FI_WriteDoubleWord(addr, data, EE_SET_PAGE);
}

/* --- Internal helpers: page scanning ------------------------------------ */

/**
 * @brief  Find the index of a page with the given state.
 * @param  state  State to search for.
 * @return Page index, or EE_NO_PAGE_FOUND_VAL.
 */
static uint8_t find_page_by_state(const E3oF_Instance* inst, EE_State_type state)
{
    for (uint8_t i = 0U; i < inst->config->page_count; i++) {
        if (get_page_state(inst, i) == state) {
            return i;
        }
    }
    return EE_NO_PAGE_FOUND_VAL;
}

/**
 * @brief  Verify that a page is fully erased (all bytes 0xFF).
 */
static bool verify_page_fully_erased(const E3oF_Instance* inst, uint8_t page)
{
    uint32_t addr = inst->sector_addrs[page];
    uint8_t  buf[16];

    for (uint32_t off = 0U; off < FLASH_PAGE_SIZE; off += 16U) {
        flash_read_element(addr + off, buf);
        for (int j = 0; j < 16; j++) {
            if (buf[j] != 0xFFU) return false;
        }
    }
    return true;
}

/* --- Internal helpers: element lookup in Flash -------------------------- */

/**
 * @brief  Find the latest Flash element for an internal ID.
 * @param  inst      Instance pointer.
 * @param  virtAddr  Internal Flash element ID to find.
 * @param  data      [out] Buffer to receive the value (size bytes).
 * @param  size      Number of data bytes to copy.
 * @return EE_OK, EE_NO_DATA, or EE_INVALID_ELEMENT.
 *
 * Walks pages in reverse chronological order (active → previous valid →
 * erasing).  Within each page scans elements from end to start so the
 * first match is the most recent value.
 */
static EE_Status find_variable_in_flash(const E3oF_Instance* inst,
                                         uint16_t virtAddr,
                                         uint8_t* data, uint8_t size)
{
    uint8_t page = inst->current_active_page;
    EE_State_type state;
    uint8_t  element[16];

    /* Walk pages backwards from active */
    for (uint8_t p = 0U; p < inst->config->page_count; p++) {
        state = get_page_state(inst, page);

        if (state != STATE_PAGE_ACTIVE &&
            state != STATE_PAGE_VALID &&
            state != STATE_PAGE_RECEIVE &&
            state != STATE_PAGE_ERASING) {
            goto next_page_scan;
        }

        /* Scan elements from end to start */
        for (uint32_t off = FLASH_PAGE_SIZE - EE_ELEMENT_SIZE;
             off >= PAGE_HEADER_SIZE;
             off -= EE_ELEMENT_SIZE) {

            /* Skip if at or past the next-write pointer on the active page */
            if (page == inst->current_active_page && off >= inst->address_next_write) {
                continue;
            }

            flash_read_element(inst->sector_addrs[page] + off, element);

            if (element_is_erased(element)) continue;

            if (element_virtaddr(element) != virtAddr) continue;

            if (!verify_element_crc(element)) {
                /* CRC mismatch — element is corrupted, skip it */
                continue;
            }

            memcpy(data, &element[4], size);
            return EE_OK;
        }

    next_page_scan:
        page = prev_page(inst, page);
    }

    return EE_NO_DATA;
}

/* --- Internal helpers: page transfer ------------------------------------ */

/**
 * @brief  Copy all current EEPROM blocks to a fresh RECEIVE page.
 *
 * Called when nb_written_elements reaches NB_MAX_WRITTEN_ELEMENTS.
 * Finds the latest Flash element for each EEPROM block and writes
 * it to a newly allocated RECEIVE page, then promotes RECEIVE → ACTIVE
 * and marks old pages ERASING.
 */
static EE_Status pages_transfer(E3oF_Instance* inst)
{
    uint8_t erased_page = find_page_by_state(inst, STATE_PAGE_ERASED);
    if (erased_page == EE_NO_PAGE_FOUND_VAL) {
        return EE_ERROR_NOERASE_PAGE;
    }

    /* Mark the new page as RECEIVE */
    EE_Status s = set_page_state(inst, erased_page, STATE_PAGE_RECEIVE);
    if (s != EE_OK) return s;

    uint8_t  old_active = inst->current_active_page;
    uint32_t write_off  = PAGE_HEADER_SIZE;

    /* Transfer each configured 12-byte EEPROM block. */
    for (uint16_t block = 0U; block < eeprom_block_count(inst->config); block++) {
        uint16_t vaddr = block_to_flash_id(block);
        uint8_t  element[16];
        uint8_t  val[EE_ELEMENT_PAYLOAD_SIZE];

        /* Read latest block from Flash (or shadow if any byte is dirty). */
        if (block_has_written_bytes(inst, block)) {
            block_from_shadow(inst, block, val);
        } else {
            EE_Status rs = find_variable_in_flash(inst, vaddr, val, EE_ELEMENT_PAYLOAD_SIZE);
            if (rs != EE_OK) continue; /* block never written: skip */
        }

        build_element(vaddr, val, EE_ELEMENT_PAYLOAD_SIZE, element);
        fill_element_crc(element);

        uint64_t* data64 = (uint64_t*)element;
        s = FI_WriteDoubleWord(inst->sector_addrs[erased_page] + write_off,
                               data64, EE_TRANSFER);
        if (s != EE_OK) return EE_TRANSFER_ERROR;

        write_off += EE_ELEMENT_SIZE;
    }

    /* Promote RECEIVE → ACTIVE */
    s = set_page_state(inst, erased_page, STATE_PAGE_ACTIVE);
    if (s != EE_OK) return s;

    /* Mark old pages ERASING */
    uint8_t p = old_active;
    for (uint8_t i = 0U; i < inst->config->page_count; i++) {
        if (p == erased_page) break; /* do not erase the new active page */
        EE_State_type st = get_page_state(inst, p);
        if (st == STATE_PAGE_ACTIVE || st == STATE_PAGE_VALID) {
            set_page_state(inst, p, STATE_PAGE_ERASING);
        }
        p = prev_page(inst, p);
    }

    /* Update instance state */
    inst->current_active_page = erased_page;
    inst->address_next_write  = write_off;
    inst->nb_written_elements = (uint16_t)((write_off - PAGE_HEADER_SIZE) / EE_ELEMENT_SIZE);

    return EE_OK;
}

/* --- Internal: swap marker ---------------------------------------------- */

/**
 * @brief  Write a swap-marker element to both banks.
 * @note   Uses reserved VirtAddr 0xFFFE with a zero-data payload.
 */
static EE_Status write_swap_marker(E3oF_Instance* inst)
{
    uint8_t  element[16];
    uint8_t  zero[12] = {0};
    uint64_t* data64 = (uint64_t*)element;

    build_element(VIRTADDR_SWAP_MARKER, zero, sizeof(zero), element);
    fill_element_crc(element);

    /* Write to inactive bank */
    EE_Status s = FI_WriteDoubleWord(
        inst->sector_addrs[inst->current_active_page] + inst->address_next_write,
        data64, EE_SIMPLE_WRITE);
    if (s != EE_OK) return s;

    /* Write to active bank (mirror) — last element slot on first page
     * so it never conflicts with mirrored data elements. */
    s = FI_WriteDoubleWord(
        inst->mirror_addrs[0] + FLASH_PAGE_SIZE - EE_ELEMENT_SIZE,
        data64, EE_SIMPLE_WRITE);

    return s;
}

/**
 * @brief  Check if a swap marker exists in the inactive bank.
 * @return true if swap marker found with valid CRC.
 */
static bool check_swap_marker(const E3oF_Instance* inst)
{
    uint8_t element[16];

    for (uint8_t p = 0U; p < inst->config->page_count; p++) {
        uint32_t addr = inst->sector_addrs[p];
        for (uint32_t off = PAGE_HEADER_SIZE; off < FLASH_PAGE_SIZE; off += EE_ELEMENT_SIZE) {
            flash_read_element(addr + off, element);
            if (element_is_erased(element)) continue; /* skip gaps */
            if (element_virtaddr(element) == VIRTADDR_SWAP_MARKER &&
                verify_element_crc(element)) {
                return true;
            }
        }
    }
    return false;
}

/* --- Internal: populate shadow RAM from Flash --------------------------- */

static void populate_shadow_ram(E3oF_Instance* inst)
{
    for (uint16_t block = 0U; block < eeprom_block_count(inst->config); block++) {
        uint16_t vaddr = block_to_flash_id(block);
        uint16_t start = block_start_index(block);
        uint8_t  len = block_payload_size(inst->config, block);
        uint8_t  val[EE_ELEMENT_PAYLOAD_SIZE];

        if (find_variable_in_flash(inst, vaddr, val, EE_ELEMENT_PAYLOAD_SIZE) == EE_OK) {
            memcpy(&inst->config->shadow_ram[start], val, len);
        }
    }
}

/* --- Internal: erase spare pages ---------------------------------------- */

static EE_Status erase_spare_pages(E3oF_Instance* inst, EE_Erase_type eraseType)
{
    EE_Status s;
    uint8_t page = next_page(inst, inst->current_active_page);

    for (uint8_t i = 0U; i < inst->config->page_count; i++) {
        EE_State_type st = get_page_state(inst, page);

        if (st == STATE_PAGE_ACTIVE || st == STATE_PAGE_RECEIVE) {
            page = next_page(inst, page);
            continue;
        }

        if (eraseType == EE_FORCED_ERASE) {
            s = FI_PageErase(inst->sector_addrs[page], 1U);
            if (s != EE_OK) return s;
        } else {
            /* EE_CONDITIONAL_ERASE — only erase if not already erased */
            if (!verify_page_fully_erased(inst, page)) {
                s = FI_PageErase(inst->sector_addrs[page], 1U);
                if (s != EE_OK) return s;
            }
        }

        if (i == inst->config->page_count - 1U) break;
        page = next_page(inst, page);
    }

    return EE_OK;
}

/* --- Internal: validate a zero-based EEPROM byte range ------------------ */

static bool is_valid_eeprom_range(const E3oF_Instance* inst, uint16_t virtAddr, uint16_t size)
{
    if (size == 0U) {
        return false;
    }

    uint32_t end_addr = (uint32_t)virtAddr + (uint32_t)size;
    return end_addr <= eeprom_size(inst->config);
}

/* ========================================================================
 *  PUBLIC API
 *  ======================================================================== */

/* --- E3oF_Init ---------------------------------------------------------- */

EE_Status E3oF_Init(E3oF_Instance* inst,
                    const E3oF_Config* config,
                    EE_Erase_type eraseType)
{
    EE_Status s;

    if (inst == NULL) return EE_INVALID_PAGE;

    s = validate_config(config);
    if (s != EE_OK) return s;

    memset(inst, 0, sizeof(*inst));
    inst->config = config;
    memset(inst->config->shadow_ram, 0, eeprom_size(inst->config));
    memset(inst->config->written_flags, 0, written_flag_bytes(inst->config));

    /* 1. Validate bank config */
    s = FI_CheckBankConfig();
    if (s != EE_OK) return s;

    /* 2. Detect banks */
    inst->active_bank_base   = FI_DetectActiveBankBase();
    inst->inactive_bank_base = FI_DetectInactiveBankBase();

    /* 3. Resolve sector addresses */
    FI_ResolveSectorAddresses(inst->inactive_bank_base,
                              inst->config->sector_offsets,
                              inst->config->page_count,
                              inst->sector_addrs);

    /* 4. Resolve mirror addresses (active bank) */
    for (uint8_t i = 0U; i < inst->config->page_count; i++) {
        inst->mirror_addrs[i] = FI_MirrorSectorAddress(
            inst->active_bank_base,
            inst->config->sector_offsets[i]);
    }

    /* 5. NMI / ECC cleanup scan across all pages */
    inst->cleanup_phase = 1U;
    {
        uint8_t dummy[16];
        for (uint8_t p = 0U; p < inst->config->page_count; p++) {
            for (uint32_t off = 0U; off < FLASH_PAGE_SIZE; off += EE_ELEMENT_SIZE) {
                inst->address_read = inst->sector_addrs[p] + off;
                flash_read_element(inst->address_read, dummy);
            }
        }
    }
    inst->cleanup_phase = 0U;

    /* 6. Check for swap marker */
    inst->was_swapped = check_swap_marker(inst);

    /* 7. Scan pages: find each state */
    uint8_t active_page  = find_page_by_state(inst, STATE_PAGE_ACTIVE);
    uint8_t receive_page = find_page_by_state(inst, STATE_PAGE_RECEIVE);
    uint8_t valid_page   = find_page_by_state(inst, STATE_PAGE_VALID);

    /* If no active/receive/valid pages and this was a swap,
     * recover shadow RAM from the mirrored data (on pages without
     * state headers), then format to reset page state. */
    if (active_page  == EE_NO_PAGE_FOUND_VAL &&
        receive_page == EE_NO_PAGE_FOUND_VAL &&
        valid_page   == EE_NO_PAGE_FOUND_VAL) {

        if (inst->was_swapped) {
            /* Populate shadow RAM first, THEN format. Format clears
             * shadow RAM and written flags, so the populate must
             * happen after the format. */
            s = E3oF_Format(inst, EE_FORCED_ERASE);
            if (s != EE_OK) return s;
            populate_shadow_ram(inst);
            /* Mark all bytes dirty so the next E3oF_Sync will
             * commit the recovered shadow RAM values to Flash. */
            for (uint16_t idx = 0U; idx < eeprom_size(inst->config); idx++) {
                byte_set_written(inst, idx);
            }
            FI_CacheFlush();
            return EE_OK;
        }

        return E3oF_Format(inst, EE_FORCED_ERASE);
    }

    /* 8. Recover interrupted transfer */
    if (receive_page != EE_NO_PAGE_FOUND_VAL) {
        /* Transfer was in progress — resume by completing it */
        s = pages_transfer(inst);
        if (s != EE_OK) {
            /* Transfer recovery failed; force format */
            return E3oF_Format(inst, EE_FORCED_ERASE);
        }
        /* pages_transfer updates current_active_page */
    } else if (active_page != EE_NO_PAGE_FOUND_VAL) {
        inst->current_active_page = active_page;
    } else {
        /* No active page but valid pages exist — mark next after last valid as ACTIVE */
        uint8_t p = valid_page;
        for (uint8_t i = 0U; i < inst->config->page_count; i++) {
            if (get_page_state(inst, p) != STATE_PAGE_VALID) break;
            p = prev_page(inst, p);
        }
        /* p is now one before the first valid page */
        uint8_t candidate = next_page(inst, p);
        s = set_page_state(inst, candidate, STATE_PAGE_ACTIVE);
        if (s != EE_OK) return s;
        inst->current_active_page = candidate;
    }

    /* 9. Count written elements and find write pointer */
    inst->nb_written_elements = 0U;
    inst->address_next_write  = PAGE_HEADER_SIZE;

    {
        uint32_t addr = inst->sector_addrs[inst->current_active_page];
        uint8_t  buf[16];
        for (uint32_t off = PAGE_HEADER_SIZE; off < FLASH_PAGE_SIZE; off += EE_ELEMENT_SIZE) {
            flash_read_element(addr + off, buf);
            if (element_is_erased(buf)) break;
            inst->nb_written_elements++;
            inst->address_next_write = off + EE_ELEMENT_SIZE;
        }
    }

    /* Count elements from VALID pages (walking backwards from active) */
    {
        uint8_t p = prev_page(inst, inst->current_active_page);
        for (uint8_t i = 0U; i < inst->config->page_count - 1U; i++) {
            EE_State_type st = get_page_state(inst, p);
            if (st == STATE_PAGE_VALID) {
                inst->nb_written_elements = (uint16_t)(
                    inst->nb_written_elements + NB_MAX_ELEMENTS_BY_PAGE);
            } else if (st != STATE_PAGE_ERASING) {
                break;
            }
            p = prev_page(inst, p);
        }
    }

    /* 10. Populate shadow RAM from Flash */
    populate_shadow_ram(inst);

    /* 11. Clear all written flags */
    memset(inst->config->written_flags, 0, written_flag_bytes(inst->config));

    /* 12. Erase spare pages */
    s = erase_spare_pages(inst, eraseType);
    if (s != EE_OK) return s;

    /* 13. Flush caches */
    FI_CacheFlush();

    /* 14. Dummy write to stabilise flash state */
    {
        uint64_t zero[2] = {0ULL, 0ULL};
        FI_WriteDoubleWord(inst->sector_addrs[inst->current_active_page],
                           zero, EE_INIT_WRITE);
    }

    return EE_OK;
}

/* --- E3oF_Format -------------------------------------------------------- */

EE_Status E3oF_Format(E3oF_Instance* inst, EE_Erase_type eraseType)
{
    EE_Status s;

    if (inst == NULL) return EE_INVALID_PAGE;
    if (inst->config == NULL) return EE_INVALID_CONFIG;

    /* Erase all pages */
    for (uint8_t i = 0U; i < inst->config->page_count; i++) {
        if (eraseType == EE_CONDITIONAL_ERASE &&
            verify_page_fully_erased(inst, i)) {
            continue;
        }
        s = FI_PageErase(inst->sector_addrs[i], 1U);
        if (s != EE_OK) return s;
    }

    /* Set page 0 as ACTIVE */
    s = set_page_state(inst, 0U, STATE_PAGE_ACTIVE);
    if (s != EE_OK) return s;

    /* Reset instance state */
    memset(inst->config->shadow_ram, 0, eeprom_size(inst->config));
    memset(inst->config->written_flags, 0, written_flag_bytes(inst->config));
    inst->current_active_page = 0U;
    inst->address_next_write  = PAGE_HEADER_SIZE;
    inst->nb_written_elements = 0U;

    FI_CacheFlush();

    return EE_OK;
}

/* --- E3oF_Read ---------------------------------------------------------- */

EE_Status E3oF_Read(E3oF_Instance* inst, uint16_t virtAddr, uint8_t* data, uint16_t size)
{
    if (inst == NULL) return EE_INVALID_PAGE;
    if (inst->config == NULL) return EE_INVALID_CONFIG;

    if (data == NULL || !is_valid_eeprom_range(inst, virtAddr, size)) {
        return EE_INVALID_VIRTUALADDRESS;
    }

    memcpy(data, &inst->config->shadow_ram[virtAddr], size);
    return EE_OK;
}

/* --- E3oF_Write --------------------------------------------------------- */

EE_Status E3oF_Write(E3oF_Instance* inst, uint16_t virtAddr,
                     const uint8_t* data, uint16_t size)
{
    if (inst == NULL) return EE_INVALID_PAGE;
    if (inst->config == NULL) return EE_INVALID_CONFIG;

    if (data == NULL || !is_valid_eeprom_range(inst, virtAddr, size)) {
        return EE_INVALID_VIRTUALADDRESS;
    }

    for (uint16_t offset = 0U; offset < size; offset++) {
        uint16_t byte_idx = (uint16_t)(virtAddr + offset);

        /* Write to shadow RAM and mark this EEPROM byte dirty. */
        inst->config->shadow_ram[byte_idx] = data[offset];
        byte_set_written(inst, byte_idx);
    }

    return EE_OK;
}

/* --- E3oF_Sync ---------------------------------------------------------- */

EE_Status E3oF_Sync(E3oF_Instance* inst)
{
    if (inst == NULL) return EE_INVALID_PAGE;
    if (inst->config == NULL) return EE_INVALID_CONFIG;

    EE_Status s;
    uint8_t   element[16];
    bool      transfer_done = false;

    for (uint16_t block = 0U; block < eeprom_block_count(inst->config); block++) {
        if (!block_has_written_bytes(inst, block)) continue;

        /* If current page is full, transfer before writing */
        if (inst->nb_written_elements >= max_written_elements(inst->config)) {
            s = pages_transfer(inst);
            if (s != EE_OK) return s;
            transfer_done = true;
        }

        uint16_t vaddr = block_to_flash_id(block);
        uint8_t val[EE_ELEMENT_PAYLOAD_SIZE];
        block_from_shadow(inst, block, val);

        build_element(vaddr, val, EE_ELEMENT_PAYLOAD_SIZE, element);
        fill_element_crc(element);

        uint64_t* data64 = (uint64_t*)element;
        s = FI_WriteDoubleWord(
            inst->sector_addrs[inst->current_active_page] + inst->address_next_write,
            data64, EE_SIMPLE_WRITE);
        if (s != EE_OK) return s;

        inst->address_next_write += EE_ELEMENT_SIZE;
        inst->nb_written_elements++;

        block_clear_written_bytes(inst, block);
    }

    if (transfer_done) {
        return EE_CLEANUP_REQUIRED;
    }
    return EE_OK;
}

/* --- E3oF_PendingWrites ------------------------------------------------- */

uint16_t E3oF_PendingWrites(E3oF_Instance* inst)
{
    if (inst == NULL) return 0U;
    if (inst->config == NULL) return 0U;

    uint16_t count = 0U;
    for (uint16_t idx = 0U; idx < eeprom_size(inst->config); idx++) {
        if (byte_is_written(inst, idx)) count++;
    }
    return count;
}

/* --- E3oF_CleanUp ------------------------------------------------------- */

EE_Status E3oF_CleanUp(E3oF_Instance* inst)
{
    if (inst == NULL) return EE_INVALID_PAGE;
    if (inst->config == NULL) return EE_INVALID_CONFIG;

    EE_Status s;

    /* Find erase groups: consecutive ERASING pages */
    /* Use ping-pong: first group of up to half the configured pages */
    uint8_t group_start = EE_NO_PAGE_FOUND_VAL;
    uint8_t group_count = 0U;
    uint8_t max_group   = (uint8_t)((inst->config->page_count + 1U) / 2U); /* ceil */

    for (uint8_t p = 0U; p < inst->config->page_count; p++) {
        if (get_page_state(inst, p) == STATE_PAGE_ERASING) {
            if (group_start == EE_NO_PAGE_FOUND_VAL) {
                group_start = p;
            }
            group_count++;
        } else {
            if (group_count > 0U && group_count <= max_group) {
                /* Erase this group */
                for (uint8_t i = 0U; i < group_count; i++) {
                    s = FI_PageErase(inst->sector_addrs[group_start + i], 1U);
                    if (s != EE_OK) return s;
                }
            }
            group_start = EE_NO_PAGE_FOUND_VAL;
            group_count = 0U;
        }
    }

    /* Erase any remaining group */
    if (group_count > 0U && group_start != EE_NO_PAGE_FOUND_VAL) {
        for (uint8_t i = 0U; i < group_count; i++) {
            s = FI_PageErase(inst->sector_addrs[group_start + i], 1U);
            if (s != EE_OK) return s;
        }
    }

    FI_CacheFlush();
    return EE_OK;
}

/* --- E3oF_CleanUp_IT ---------------------------------------------------- */

EE_Status E3oF_CleanUp_IT(E3oF_Instance* inst)
{
    if (inst == NULL) return EE_INVALID_PAGE;
    if (inst->config == NULL) return EE_INVALID_CONFIG;

    /* Find first ERASING group and start IT erase */
    uint8_t group_start = EE_NO_PAGE_FOUND_VAL;
    uint8_t group_count = 0U;

    for (uint8_t p = 0U; p < inst->config->page_count; p++) {
        if (get_page_state(inst, p) == STATE_PAGE_ERASING) {
            if (group_start == EE_NO_PAGE_FOUND_VAL) {
                group_start = p;
            }
            group_count++;
        } else if (group_count > 0U) {
            break; /* erase first group only in IT mode */
        }
    }

    if (group_count == 0U || group_start == EE_NO_PAGE_FOUND_VAL) {
        return EE_ERROR_NOERASING_PAGE;
    }

    (void)group_count;
    return FI_PageErase_IT(inst->sector_addrs[group_start], 1U);
}

/* --- E3oF_EndOfCleanup_UserCallback (weak) ------------------------------ */

__attribute__((weak))
void E3oF_EndOfCleanup_UserCallback(E3oF_Instance* inst)
{
    (void)inst;
    /* Application provides the real implementation */
}

/* --- E3oF_DeleteCorruptedFlashAddress ----------------------------------- */

EE_Status E3oF_DeleteCorruptedFlashAddress(E3oF_Instance* inst, uint32_t address)
{
    (void)inst;
    return FI_DeleteCorruptedFlashAddress(address);
}

/* --- E3oF_PrepareSwap --------------------------------------------------- */

EE_Status E3oF_PrepareSwap(E3oF_Instance* inst)
{
    if (inst == NULL) return EE_INVALID_PAGE;
    if (inst->config == NULL) return EE_INVALID_CONFIG;

    EE_Status s;

    /* 1. Sync all dirty data to inactive bank */
    s = E3oF_Sync(inst);
    if (s != EE_OK && s != EE_CLEANUP_REQUIRED) return s;
    /* If cleanup is needed, caller should have handled it; proceed anyway */

    /* 2. Mirror: copy active + valid page elements AND page state to active bank */
    uint8_t page = inst->current_active_page;
    for (uint8_t p = 0U; p < inst->config->page_count; p++) {
        EE_State_type st = get_page_state(inst, page);
        uint32_t src_addr  = inst->sector_addrs[page];
        uint32_t dst_addr  = inst->mirror_addrs[page];

        if (st == STATE_PAGE_ACTIVE || st == STATE_PAGE_VALID) {
            uint8_t  element[16];
            uint32_t max_off;

            /* Copy page state header to the mirror bank */
            uint64_t header[2];
            header[0] = PAGESTAT_MAGIC;
            header[1] = PAGESTAT_MAGIC;
            uint32_t header_off = 0U;
            switch (st) {
            case STATE_PAGE_ACTIVE:  header_off = 16U; break;
            case STATE_PAGE_VALID:   header_off = 32U; break;
            default: break;
            }
            if (header_off > 0U) {
                s = FI_WriteDoubleWord(dst_addr + header_off, header, EE_SET_PAGE);
                if (s != EE_OK) return s;
            }

            if (st == STATE_PAGE_ACTIVE) {
                max_off = inst->address_next_write;
            } else {
                max_off = FLASH_PAGE_SIZE;
            }

            for (uint32_t off = PAGE_HEADER_SIZE; off < max_off; off += EE_ELEMENT_SIZE) {
                flash_read_element(src_addr + off, element);
                if (element_is_erased(element)) continue;

                uint64_t* data64 = (uint64_t*)element;
                s = FI_WriteDoubleWord(dst_addr + off, data64, EE_TRANSFER);
                if (s != EE_OK) return s;
            }
        }

        page = prev_page(inst, page);
    }

    /* 3. Write swap marker */
    s = write_swap_marker(inst);
    if (s != EE_OK) return s;

    FI_CacheFlush();
    return EE_OK;
}

/* --- E3oF_WasSwapped ---------------------------------------------------- */

bool E3oF_WasSwapped(E3oF_Instance* inst)
{
    if (inst == NULL) return false;
    return inst->was_swapped;
}
