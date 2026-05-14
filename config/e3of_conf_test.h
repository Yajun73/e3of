/**
 * @file    e3of_conf_test.h
 * @brief   E3oF configuration for PC-based testing (mock flash backend).
 */

#ifndef E3OF_CONF_TEST_H
#define E3OF_CONF_TEST_H

/* --------------------------------------------------------------------------
 *  Flash geometry
 *  -------------------------------------------------------------------------- */

/** Size of one Flash bank in bytes. */
#define FLASH_BANK_SIZE          0x100000UL

/** Page (sector) size in bytes — STM32H5 uses 8 KB sectors. */
#define FLASH_PAGE_SIZE          8192U

/** Number of EEPROM pages (Flash sectors). Minimum 2. */
#define PAGES_NUMBER             2U

/** Endurance multiplier (1 = 10K erase cycles per page). */
#define CYCLES_NUMBER            1U

/** Extra pages to delay transfers (can be zero). */
#define GUARD_PAGES_NUMBER       0U

/** Design endurance target in years. */
#define E3OF_YEARS_TARGET        5U

/* --------------------------------------------------------------------------
 *  Sector offsets (bank-relative)
 *  -------------------------------------------------------------------------- */

#define EEPROM_SECTOR_OFFSETS    { 0x000000UL, 0x002000UL }

/* --------------------------------------------------------------------------
 *  Variable definitions
 *
 *  Format: { VirtAddr, data_size, shadow_offset }
 *  - VirtAddr:   unique 16-bit ID (0x0000 and 0xFFFF reserved)
 *  - data_size:  1, 2, 4, 8, or 12 bytes
 *  - shadow_offset: byte offset into shadow RAM (must not overlap)
 *  -------------------------------------------------------------------------- */

#define E3OF_VARIABLES \
    { 0x0001U, 4, 0 }, \
    { 0x0002U, 2, 4 }, \
    { 0x0003U, 1, 6 }

#define E3OF_VARIABLE_COUNT      3U
#define E3OF_SHADOW_RAM_SIZE     7U

#endif /* E3OF_CONF_TEST_H */
