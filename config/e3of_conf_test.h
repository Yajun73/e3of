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

/** Maximum pages supported by one runtime instance in this build. */
#define E3OF_MAX_PAGES           4U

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

#endif /* E3OF_CONF_TEST_H */
