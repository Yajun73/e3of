/**
 * @file    e3of_conf_h5.h
 * @brief   E3oF configuration for STM32H563 production build.
 */

#ifndef E3OF_CONF_H5_H
#define E3OF_CONF_H5_H

/* --------------------------------------------------------------------------
 *  Flash geometry
 *  -------------------------------------------------------------------------- */

/** Size of one Flash bank in bytes (H563: 1 MB per bank). */
#define FLASH_BANK_SIZE          0x100000UL

/** Page (sector) size in bytes — STM32H5 uses 8 KB sectors. */
#define FLASH_PAGE_SIZE          8192U

/** Number of EEPROM pages (Flash sectors). Minimum 2, any value supported. */
#define PAGES_NUMBER             4U

/** Endurance multiplier (1 = 10K erase cycles per page). */
#define CYCLES_NUMBER            1U

/** Extra pages to delay transfers. */
#define GUARD_PAGES_NUMBER       0U

/** Design endurance target in years. */
#define E3OF_YEARS_TARGET        5U

/* --------------------------------------------------------------------------
 *  Sector offsets (bank-relative)
 *
 *  Each offset must be 8 KB aligned and must NOT overlap the firmware
 *  image area.  The same offsets are used in both banks.
 *  -------------------------------------------------------------------------- */

#define EEPROM_SECTOR_OFFSETS    { 0x0F0000UL, 0x0F2000UL, 0x0F4000UL, 0x0F6000UL }

/* --------------------------------------------------------------------------
 *  Variable definitions
 *
 *  Format: { VirtAddr, data_size, shadow_offset }
 *  - VirtAddr:   unique 16-bit ID (0x0000 and 0xFFFF reserved)
 *  - data_size:  1, 2, 4, 8, or 12 bytes
 *  - shadow_offset: byte offset into shadow RAM (must not overlap)
 *  -------------------------------------------------------------------------- */

#define E3OF_VARIABLES \
    { 0x0001U, 4,  0 },  /* serial_number   */ \
    { 0x0002U, 1,  4 },  /* backlight_level */ \
    { 0x0003U, 2,  5 },  /* contrast        */ \
    { 0x0004U, 12, 7 }   /* calibration     */

#define E3OF_VARIABLE_COUNT      4U
#define E3OF_SHADOW_RAM_SIZE     19U

#endif /* E3OF_CONF_H5_H */
