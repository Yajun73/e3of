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

/** Maximum pages supported by one runtime instance in this build. */
#define E3OF_MAX_PAGES           PAGES_NUMBER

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

#endif /* E3OF_CONF_H5_H */
