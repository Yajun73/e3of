/**
 * @file    e3of_types.h
 * @brief   E3oF public type definitions.
 *
 * All types, enums, and status codes for the E3oF EEPROM emulation module.
 * This header has no platform dependencies and is safe to include anywhere.
 */

#ifndef E3OF_TYPES_H
#define E3OF_TYPES_H

#include <stdint.h>
#include <stdbool.h>

/** @addtogroup E3oF
 *  @{
 */

/** @addtogroup E3oF_Types
 *  @{
 */

/* --------------------------------------------------------------------------
 *  Status codes
 *  -------------------------------------------------------------------------- */

/**
 * @brief  EE_Status return codes for all E3oF API functions.
 * @note   Error codes occupy bits [7:0]. Bit 8 signals a cleanup request.
 *         Use EE_STATUSMASK_ERROR and EE_STATUSMASK_CLEANUP to decode.
 */
typedef enum {
    /* --- Success --------------------------------------------------------- */
    EE_OK = 0x00U,

    /* --- Errors ---------------------------------------------------------- */
    EE_ERASE_ERROR                         = 0x01U,
    EE_WRITE_ERROR                         = 0x02U,
    EE_ERROR_NOACTIVE_PAGE                 = 0x03U,
    EE_ERROR_NOERASE_PAGE                  = 0x04U,
    EE_ERROR_NOERASING_PAGE                = 0x05U,
    EE_ERROR_NOACTIVE_NORECEIVE_NOVALID_PAGE = 0x06U,
    EE_NO_DATA                             = 0x07U,
    EE_INVALID_VIRTUALADDRESS              = 0x08U,
    EE_INVALID_PAGE                        = 0x09U,
    EE_INVALID_PAGE_SEQUENCE               = 0x0AU,
    EE_INVALID_ELEMENT                     = 0x0BU,
    EE_TRANSFER_ERROR                      = 0x0CU,
    EE_DELETE_ERROR                        = 0x0DU,
    EE_INVALID_BANK_CFG                    = 0x0EU,
    EE_INVALID_CONFIG                      = 0x13U,

    /* --- Internal codes (not returned to caller) ------------------------- */
    EE_NO_PAGE_FOUND                       = 0x0FU,
    EE_PAGE_NOTERASED                      = 0x10U,
    EE_PAGE_ERASED                         = 0x11U,
    EE_PAGE_FULL                           = 0x12U,

    /* --- User-action flag ------------------------------------------------ */
    EE_CLEANUP_REQUIRED                    = 0x100U
} EE_Status;

/** Mask selecting error-code bits from an EE_Status value. */
#define EE_STATUSMASK_ERROR   ((uint16_t)0x00FFU)
/** Mask selecting the cleanup-required flag from an EE_Status value. */
#define EE_STATUSMASK_CLEANUP ((uint16_t)0x0100U)

/** Dirty-flag buffer bytes required for a shadow RAM buffer. */
#define E3OF_WRITTEN_FLAGS_SIZE(shadow_ram_size_) \
    ((uint16_t)(((uint16_t)(shadow_ram_size_) / 8U) + 1U))

/* --------------------------------------------------------------------------
 *  Erase type
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Erase policy passed to E3oF_Init and E3oF_Format.
 */
typedef enum {
    EE_FORCED_ERASE,      /**< Unconditionally erase all pages. */
    EE_CONDITIONAL_ERASE  /**< Erase only pages that are not already erased. */
} EE_Erase_type;

/* --------------------------------------------------------------------------
 *  Write type
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Write-operation classification passed to FI_WriteDoubleWord.
 * @note   Used by the platform layer to optimize 128-bit Flash programming
 *         (e.g. duplicating the header marker for EE_SET_PAGE).
 */
typedef enum {
    EE_TRANSFER,     /**< Element written during a page transfer. */
    EE_SIMPLE_WRITE, /**< Normal EEPROM block write (sync). */
    EE_SET_PAGE,     /**< Writing a page-state header marker. */
    EE_INIT_WRITE    /**< Dummy write during E3oF_Init. */
} EE_Write_type;

/* --------------------------------------------------------------------------
 *  Page state
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Logical page states for the E3oF page state machine.
 */
typedef enum {
    STATE_PAGE_ERASED  = 0,  /**< Page is fully erased (all 0xFF). */
    STATE_PAGE_RECEIVE = 1,  /**< Page is receiving data during a transfer. */
    STATE_PAGE_ACTIVE  = 2,  /**< Page is the current write target. */
    STATE_PAGE_VALID   = 3,  /**< Page is full of committed data. */
    STATE_PAGE_ERASING = 4,  /**< Page is scheduled for physical erase. */
    STATE_PAGE_INVALID = 5   /**< Page state could not be determined. */
} EE_State_type;

/* --------------------------------------------------------------------------
 *  Instance configuration
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Runtime configuration for one E3oF instance.
 *
 * Each instance can use a different Flash sector pool and caller-owned
 * EEPROM backing buffers. Public virtual addresses are zero-based byte
 * indexes in the range 0..shadow_ram_size-1.
 */
typedef struct {
    const uint32_t* sector_offsets;    /**< Bank-relative sector offsets. */
    uint8_t         page_count;        /**< Number of Flash sectors in this instance. */
    uint8_t*        shadow_ram;        /**< Caller-owned EEPROM shadow RAM. */
    uint16_t        shadow_ram_size;   /**< EEPROM byte capacity and shadow RAM size. */
    uint8_t*        written_flags;     /**< Dirty bitset, E3OF_WRITTEN_FLAGS_SIZE(shadow_ram_size) bytes. */
} E3oF_Config;

/* --------------------------------------------------------------------------
 *  Opaque instance handle
 *  -------------------------------------------------------------------------- */

/**
 * @brief  Opaque handle for one E3oF instance.
 * @note   Allocated statically by the application. The struct definition
 *         is private to e3of.c.
 */
typedef struct E3oF_Instance E3oF_Instance;

/**
 * @}
 */

/**
 * @}
 */

#endif /* E3OF_TYPES_H */
