/**
 * @file    e3of_instance.h
 * @brief   E3oF_Instance struct definition (internal header).
 *
 * Include this header ONLY in code that needs to allocate or access
 * E3oF_Instance structs (the core engine and test code).  Application
 * code that only calls the public API should include e3of.h and treat
 * the struct as opaque.
 */

#ifndef E3OF_INSTANCE_H
#define E3OF_INSTANCE_H

#include "e3of_types.h"

/* Select the right config header */
#ifdef E3OF_CONFIG_H5
#include "e3of_conf_h5.h"
#else
#include "e3of_conf_test.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

struct E3oF_Instance {
    /* Resolved physical addresses */
    uint32_t sector_addrs[PAGES_NUMBER];   /* inactive bank */
    uint32_t mirror_addrs[PAGES_NUMBER];   /* active bank (for swap) */

    /* Shadow RAM */
    uint8_t  shadow_ram[E3OF_SHADOW_RAM_SIZE];
    uint8_t  written_flags[(E3OF_VARIABLE_COUNT + 7U) / 8U];

    /* Page state */
    uint8_t  current_active_page;          /* 0 .. PAGES_NUMBER-1 */
    uint32_t address_next_write;           /* byte offset within active page */
    uint16_t nb_written_elements;          /* total elements in active + valid */

    /* Bank state */
    uint32_t inactive_bank_base;
    uint32_t active_bank_base;
    bool     was_swapped;

    /* Cleanup state */
    uint32_t address_read;                 /* last address read (for NMI recovery) */
    uint8_t  cleanup_phase;               /* 1 during page scan */
};

#ifdef __cplusplus
}
#endif

#endif /* E3OF_INSTANCE_H */
