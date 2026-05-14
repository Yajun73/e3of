# E3oF — EEPROM Emulator on FLASH

## Product Requirements Document

**Revision:** 5.0
**Date:** 2026-05-14
**Target MCU:** STM32H563 (Cortex-M33, 2 MB Flash, 640 KB SRAM)
**Design reference:** AN4894 / X-CUBE-EEPROM concepts (clean-room — no code reused)

---

## 1. Product Overview

E3oF is a multi-instance, platform-independent embedded C module that emulates EEPROM using on-chip Flash memory. It presents a byte-oriented virtual EEPROM interface — variables identified by 16-bit addresses and sized 1–12 bytes — while transparently managing Flash page wear, data retention, and power-loss resilience.

**Clean-room implementation.** E3oF is built from scratch in original C11. Its design draws on concepts documented in AN4894 and the general approach of X-CUBE-EEPROM (page state machine, circular buffer, CRC-protected elements, wear-leveling), but it contains no code from that package and has zero compile-time or link-time dependency on it. The X-CUBE-EEPROM package is reference-only and will be removed from the repository before release.

Writes are buffered in a per-instance shadow RAM and committed to Flash by a background sync task. This decouples application write latency from Flash program time and enables write-coalescing (multiple writes to the same variable between syncs produce only one Flash element).

The target board runs two identical firmware images in Flash Bank A and Bank B, with the host selecting which bank is active. E3oF always operates in the **inactive** bank — when firmware runs from Bank A, EEPROM data lives in Bank B, and vice versa. Sector addresses are configured as bank-relative offsets. On firmware image switch, E3oF mirrors data to both banks so the incoming firmware finds its EEPROM data intact.

Key design decisions:

1. **Main Flash only** — 128-bit flash lines, 8 KB sectors. No EDATA.
2. **Non-contiguous sectors** — sectors are specified as a compile-time address array.
3. **C11** — portable standard C11 (GCC, Clang, MSVC, arm-none-eabi-gcc).
4. **Multiple instances** — opaque instance struct; all API functions take an instance pointer.
5. **Shadow RAM** — 256 bytes max variable data per instance. Writes go to RAM, a background `E3oF_Sync()` task commits to Flash.
6. **Written flag** — per-variable dirty bit in RAM; synced at element (16-byte) granularity.
7. **Element layout** — 12 bytes data + 2 bytes VirtAddr + 2 bytes CRC-16 = 16 bytes (one 128-bit Flash line).
8. **Platform-independent core** — flash operations are an abstract contract. Platform layer provides `flash_interface.h` implementation.
9. **Native PC testable** — RAM-backed mock flash backend.
10. **CMake + Ninja** build system.
12. **Dual-bank firmware** — two identical firmware images in Bank A / Bank B. E3oF operates in the inactive bank. Bank-relative sector offsets. Mirror-on-sync ensures data survives firmware image switches.
13. **Doxygen** documentation on all public API.

### 1.1 Key Capabilities

- Read/write variables as raw byte arrays (1–12 bytes per variable)
- Per-instance shadow RAM: writes are fast RAM copies, sync is deferred
- Written-flag bitmask: tracks dirty variables; sync writes only what changed
- Wear-leveling via multi-page circular buffer with configurable endurance
- CRC-16 protected elements (portable software CRC)
- Power-loss safe state machine with page-header-based recovery
- Polling and interrupt-driven cleanup (page transfer + erase)
- ECC double-bit error recovery
- Multiple independent instances (e.g., config, calibration, logs)
- Dual-bank firmware support: bank-relative addressing, mirror-on-sync, zero-data-loss image switch
- Full off-target testability on Linux/Windows/macOS

### 1.2 Non-Goals

- Does not provide a filesystem or key-value store
- Does not support runtime reconfiguration (sector list, variable layout locked at compile time)
- Does not manage Flash write protection
- Does not replace an external EEPROM IC — endurance ~10K erase cycles/sector baseline
- Does not auto-sync — the application owns the sync schedule
- Has zero dependency on X-CUBE-EEPROM — no includes, no linking, no shared code

---

## 2. Target Platforms

### 2.1 Production: STM32H563 Custom Board

| Property | Value |
|---|---|
| Core | ARM Cortex-M33 @ 250 MHz |
| Flash | 2 MB, dual-bank (1 MB × 2), 8 KB sectors |
| Flash write granularity | Quad-word (128-bit) |
| TrustZone | Disabled — single-world |
| ICACHE | 16 KB (MPU marks EEPROM sectors non-cacheable) |
| EDATA | Not used |
| C standard | C11 |
| Toolchain | ARM GNU (arm-none-eabi-gcc) |

### 2.2 Development/Test: Native PC

| Property | Value |
|---|---|
| OS | Linux, Windows, macOS |
| Compiler | GCC ≥ 8, Clang ≥ 10, MSVC ≥ 2019 (C11) |
| Flash backend | RAM-backed mock |
| Build | CMake 3.21+ / Ninja |

### 2.4 Dual-Bank Firmware Architecture

The custom board stores two identical firmware images — one in Flash Bank A, one in Bank B. The host (external MCU or bootloader) selects which bank is active at boot. The E3oF module always operates in the **inactive** bank:

```
Bank A (0x08000000)              Bank B (0x08100000)
┌─────────────────────┐          ┌─────────────────────┐
│ Firmware image      │          │ Firmware image      │
│ (active or standby) │          │ (active or standby) │
├─────────────────────┤          ├─────────────────────┤
│ ...                 │          │ ...                 │
├─────────────────────┤          ├─────────────────────┤
│ E3oF sectors        │          │ E3oF sectors        │
│ (bank-relative      │          │ (bank-relative      │
│  offsets 0x0F0000+) │          │  offsets 0x0F0000+) │
└─────────────────────┘          └─────────────────────┘
```

- **Firmware runs from Bank A** → E3oF uses sectors in Bank B (physically: `0x08100000 + offset`)
- **Firmware runs from Bank B** → E3oF uses sectors in Bank A (physically: `0x08000000 + offset`)

Both banks have EEPROM sectors at the same bank-relative offsets. On `E3oF_Sync`, data is written to the inactive bank's sectors. Additionally, before a firmware image switch, the sync mirrors data to the other bank so the incoming firmware finds its EEPROM data ready.

Bank detection at boot: read the MCU's `SYSCFG` or option bytes to determine which bank the current firmware is executing from. Compute the inactive bank base address. Resolve all sector addresses as `inactive_bank_base + sector_offset[N]`.

---

## 3. Architecture

### 3.1 Layer Diagram

```
┌──────────────────────────────────────────────────────────┐
│  Application                                             │
│  E3oF_Init / E3oF_Read / E3oF_Write / E3oF_Sync         │
│  E3oF_CleanUp / E3oF_CleanUp_IT                          │
├──────────────────────────────────────────────────────────┤
│  E3oF Core (e3of.c/.h, e3of_types.h, e3of_crc.c)        │
│  - Multi-instance state machine                          │
│  - Shadow RAM + written-flag management                  │
│  - Page state machine (per instance)                     │
│  - Variable search & transfer                            │
│  - Portable CRC-16                                       │
│  - Circular buffer management                            │
│  - Platform-independent C11                              │
├──────────────────────────────────────────────────────────┤
│  Per-Instance Config (e3of_conf.h)                       │
│  - EEPROM_SectorAddresses[N]                             │
│  - PAGES_NUMBER, CYCLES_NUMBER                           │
│  - Variable definition table (VirtAddr → size + offset)  │
│  Provided by platform integrator                         │
├──────────────────────────────────────────────────────────┤
│  Flash Interface Contract (flash_interface.h)            │
│  - FI_WriteDoubleWord()                                  │
│  - FI_PageErase() / FI_PageErase_IT()                    │
│  - FI_DeleteCorruptedFlashAddress()                      │
│  - FI_CheckBankConfig() / FI_CacheFlush()                │
│  Declarations only — implementation external             │
├──────────────────────────────────────────────────────────┤
│  Platform Implementation                                 │
│  ┌──────────────────────┬──────────────────────────────┐ │
│  │ STM32H5 (production) │ Mock (PC testing)            │ │
│  │ flash_interface_h5.c │ flash_interface_mock.c       │ │
│  │ + STM32 HAL          │ RAM-backed, no dependencies  │ │
│  └──────────────────────┴──────────────────────────────┘ │
└──────────────────────────────────────────────────────────┘
```

### 3.2 Instance Model

All engine state lives in an opaque `E3oF_Instance` struct allocated by the application (statically or on the heap). Each instance is independent — it has its own sector set, shadow RAM, page state, and sync state.

```c
typedef struct E3oF_Instance E3oF_Instance;
```

The application declares instances:

```c
E3oF_Instance g_eeprom_config;   // system configuration storage
E3oF_Instance g_eeprom_calib;    // calibration data storage
```

### 3.3 Shadow RAM & Write Buffering

Each instance owns a shadow RAM buffer where variable data resides. The buffer size is the sum of all defined variable sizes, capped at 256 bytes per instance.

```
Application write:
  E3oF_Write(inst, virtAddr=5, data, size=4)
    → memcpy to shadow_ram[var_def.offset .. var_def.offset+3]
    → set written_flags bit for variable 5
    → return EE_OK  (no Flash access)

Background sync:
  E3oF_Sync(inst)
    → For each variable with written_flags bit set:
        Build 16-byte Flash element: [data(12) | CRC(2) | VirtAddr(2)]
        FI_WriteDoubleWord to active page at next free offset
        Clear written_flags bit
    → If element threshold hit: trigger transfer & cleanup
```

**Read path:** `E3oF_Read` checks the written flag first. If dirty, it returns the shadow RAM value (giving the caller read-your-writes semantics). If clean, it searches Flash for the latest committed element.

### 3.4 Written Flag

Each variable has a single dirty bit in a compact bitmask inside the instance. The flag is set by `E3oF_Write` and cleared by `E3oF_Sync` after the Flash element is programmed.

Granularity is per-variable, which maps to one 16-byte Flash element. If a 12-byte variable is written, the entire 12-byte data goes into one element — you cannot partially sync a variable. This is "element alignment" for the written flag.

### 3.5 Flash Element Layout

One element = one 128-bit Flash word (16 bytes):

```
Bits 127..32     Bits 31..16     Bits 15..0
┌───────────────┬───────────────┬──────────┐
│ Data          │ CRC-16        │ VirtAddr │
│ (96 bits)     │               │ (16-bit) │
│ 12 bytes      │               │          │
└───────────────┴───────────────┴──────────┘
```

- **Data** (bits 127:32, 12 bytes) — the variable's value. Variables smaller than 12 bytes occupy the least-significant bytes of this field; upper bytes are zero.
- **CRC-16** (bits 31:16) — CRC-16-ARC (polynomial `0x8005`), software-computed over the entire element.
- **VirtAddr** (bits 15:0) — variable ID. 0x0000 and 0xFFFF reserved.

### 3.6 Page Layout

Each 8 KB Flash sector = one logical page:

```
┌────────────────────────────────────────────────────┐
│ Header Slot 0 │ Slot 1 │ Slot 2 │ Slot 3          │  ← PAGE_HEADER_SIZE
│ (page state)  │        │        │                  │     = 4 × 16 = 64 bytes
├────────────────────────────────────────────────────┤
│ Element 0     │ Element 1 │ ...     │ Elem 507     │  ← data area
│ (variable)    │           │         │              │     = 8128 bytes
└────────────────────────────────────────────────────┘
                              = 508 elements per page
```

Page state encoded by which header slot is programmed with marker `0xAAAAAAAAAAAAAAAA`:

| State | Slot Written | Meaning |
|---|---|---|
| `ERASED` | None (all 0xFF...FF) | Ready for use |
| `RECEIVE` | 1 | Accepting data during transfer |
| `ACTIVE` | 2 | Accepting sync writes |
| `VALID` | 3 | Full |
| `ERASING` | 4 | Scheduled for erase |

State machine: **ERASED → RECEIVE → ACTIVE → VALID → ERASING → ERASED → ...**

### 3.7 Circular Buffer & Wear-Leveling

Pages form a logical circular buffer 0..PAGES_NUMBER-1. When total written elements reach `NB_MAX_WRITTEN_ELEMENTS` (half of total capacity), a page transfer triggers:

1. Find the latest Flash element for each variable across all VALID pages
2. Write fresh elements to a new RECEIVE page
3. Mark old pages ERASING
4. Cleanup (physical erase) completes the cycle, erasing pages in two ping-pong groups

---

## 4. Configuration

All parameters are compile-time constants per instance, set in `e3of_conf.h` (provided by integrator).

### 4.1 Sector Address Array (Bank-Relative Offsets)

Sectors are configured as **offsets from the bank base address**, not absolute addresses. At runtime, the inactive bank base is added to each offset to produce the physical address.

```c
#define EEPROM_SECTOR_OFFSETS    { 0x0F0000, 0x0F2000, 0x0F4000, 0x0F6000 }
#define FLASH_BANK_SIZE          0x100000   // 1 MB per bank on H563
```

The platform layer resolves physical addresses at runtime:

```c
uint32_t inactive_bank_base = E3oF_DetectInactiveBankBase();
// If running from Bank A (0x08000000): inactive_bank_base = 0x08100000
// If running from Bank B (0x08100000): inactive_bank_base = 0x08000000
// Physical address = inactive_bank_base + EEPROM_SECTOR_OFFSETS[n]
```

Constraints:
- Each offset must be 8 KB aligned within the bank
- Offsets must not fall within the firmware image area of either bank
- Offsets must not overlap other reserved regions
- The same offsets are used in both banks (mirrored layout)
- Minimum 2 entries

### 4.2 Variable Definition Table

Rather than a simple `NB_OF_VARIABLES` count, each variable is defined with its virtual address, data size (1–12 bytes), and offset within the 256-byte shadow RAM:

```c
#define E3OF_VARIABLES \
    { 0x0001, 4, 0   },  /* Var 1: 4 bytes at shadow[0..3]   */ \
    { 0x0002, 2, 4   },  /* Var 2: 2 bytes at shadow[4..5]   */ \
    { 0x0003, 1, 6   },  /* Var 3: 1 byte  at shadow[6]      */ \
    { 0x0004, 12, 8  },  /* Var 4: 12 bytes at shadow[8..19] */ \
    { 0x0005, 4, 20  },  /* Var 5: 4 bytes at shadow[20..23] */

#define E3OF_VARIABLE_COUNT   5
#define E3OF_SHADOW_RAM_SIZE  24   // sum of all sizes, max 256
```

The integrator is responsible for ensuring:
- Offsets do not overlap
- Total shadow RAM size ≤ 256 bytes
- Variable sizes are 1, 2, 4, 8, or 12 bytes
- Virtual addresses are unique, non-zero, non-0xFFFF

### 4.3 Required Parameters

| Parameter | Type | Constraints | Description |
|---|---|---|---|
| `EEPROM_SECTOR_OFFSETS` | `uint32_t[]` | ≥ 2 entries, 8 KB aligned within bank | Bank-relative offsets for EEPROM sectors |
| `PAGES_NUMBER` | `uint8_t` | ≥ 2, any value (odd or even), equals array length | Number of EEPROM pages |
| `FLASH_BANK_SIZE` | `uint32_t` | Default 0x100000 (1 MB) | Size of one Flash bank |
| `CYCLES_NUMBER` | `uint8_t` | ≥ 1 | Endurance multiplier (N × 10K cycles) |
| `E3OF_VARIABLES` | var_def[] | Up to 256 bytes total data | Variable definitions (addr, size, offset) |
| `E3OF_VARIABLE_COUNT` | `uint8_t` | 1..255 | Number of variables |
| `E3OF_SHADOW_RAM_SIZE` | `uint8_t` | 1..256 | Total shadow RAM bytes |
| `GUARD_PAGES_NUMBER` | `uint8_t` | 0, 1, 2, ... (any value) | Extra pages to reduce transfer frequency |
| `E3OF_YEARS_TARGET` | `uint8_t` | Default 5 | Design endurance target in years |

### 4.4 Derived Values

```
NB_MAX_ELEMENTS_BY_PAGE  = (8192 − 64) / 16 = 508
NB_MAX_WRITTEN_ELEMENTS  = (508 × PAGES_NUMBER) / 2
```

### 4.5 Endurance-Guaranteed Minimum Sync Interval

E3oF computes the **minimum allowed sync interval** to guarantee the configured endurance target. The application must not call `E3oF_Sync` more frequently than this interval (worst case: all variables dirty on every sync).

```
LIFETIME_ELEMENTS  = CYCLES_NUMBER × 10,000 × 508 × PAGES_NUMBER / 2
TARGET_SECONDS     = E3OF_YEARS_TARGET × 365 × 86,400

MIN_SYNC_INTERVAL_SEC = ⌈E3OF_VARIABLE_COUNT × TARGET_SECONDS / LIFETIME_ELEMENTS⌉
```

As compile-time constants:

```c
#define E3OF_SECONDS_PER_YEAR       31557600UL    // 365.25 days
#define E3OF_ERASE_CYCLES_PER_PAGE  10000UL
#define E3OF_ELEMENTS_PER_PAGE      508UL

#define E3OF_LIFETIME_ELEMENTS \
    ((uint64_t)(CYCLES_NUMBER) * E3OF_ERASE_CYCLES_PER_PAGE * E3OF_ELEMENTS_PER_PAGE * (PAGES_NUMBER) / 2)

#define E3OF_TARGET_SECONDS \
    ((uint64_t)(E3OF_YEARS_TARGET) * E3OF_SECONDS_PER_YEAR)

#define E3OF_MIN_SYNC_INTERVAL_SEC \
    ((uint32_t)(((uint64_t)(E3OF_VARIABLE_COUNT) * E3OF_TARGET_SECONDS + E3OF_LIFETIME_ELEMENTS - 1) / E3OF_LIFETIME_ELEMENTS))
```

**Example:** PAGES_NUMBER=2, CYCLES_NUMBER=1, E3OF_VARIABLE_COUNT=10, E3OF_YEARS_TARGET=5
→ `E3OF_MIN_SYNC_INTERVAL_SEC` = 311 seconds (≈ 5.2 minutes). The application must sync at most every 5.2 minutes.

**Example:** PAGES_NUMBER=3, otherwise same → 207 seconds (≈ 3.5 minutes).

The application can assert compliance at compile time against its own sync period:

```c
#define APP_SYNC_PERIOD_SEC  300   // application's configured sync period
_Static_assert(APP_SYNC_PERIOD_SEC >= E3OF_MIN_SYNC_INTERVAL_SEC,
               "Sync period too short for 5-year endurance target");
```

**Note:** This is worst-case (all variables dirty every sync). If the application has a subset of hot variables, actual endurance will be proportionally longer.

### 4.6 Compile-Time Safety Checks

```c
_Static_assert(PAGES_NUMBER >= 2,
               "PAGES_NUMBER must be at least 2");
_Static_assert(E3OF_SHADOW_RAM_SIZE <= 256,
               "Shadow RAM exceeds 256-byte limit per instance");
_Static_assert(E3OF_VARIABLE_COUNT <= (PAGES_NUMBER * E3OF_ELEMENTS_PER_PAGE / 2),
               "Too many variables for configured page count");
```

### 4.7 CRC Configuration

CRC-16-ARC (polynomial `0x8005`), portable software implementation (lookup-table).

### 4.8 Example Configuration (STM32H563)

```c
#define FLASH_BANK_SIZE          0x100000   // 1 MB per bank
#define EEPROM_SECTOR_OFFSETS    { 0x0F0000, 0x0F2000, 0x0F4000, 0x0F6000 }
#define PAGES_NUMBER             4
#define CYCLES_NUMBER            1
#define GUARD_PAGES_NUMBER       0
#define E3OF_YEARS_TARGET        5

#define E3OF_VARIABLES \
    { 0x0001, 4, 0  },   /* serial_number   */ \
    { 0x0002, 1, 4  },   /* backlight_level */ \
    { 0x0003, 2, 5  },   /* contrast        */ \
    { 0x0004, 12, 7 },   /* calibration     */

#define E3OF_VARIABLE_COUNT   4
#define E3OF_SHADOW_RAM_SIZE  19

// Computed: E3OF_LIFETIME_ELEMENTS      = 10,160,000
// Computed: E3OF_MIN_SYNC_INTERVAL_SEC  = 62 sec (≈ 1.0 min)
// Application must sync no faster than every 62 seconds (all vars dirty worst-case)
//
// Running from Bank A (0x08000000):
//   Physical sectors: 0x080F0000, 0x080F2000, 0x080F4000, 0x080F6000
// Running from Bank B (0x08100000):
//   Physical sectors: 0x081F0000, 0x081F2000, 0x081F4000, 0x081F6000
// Flash consumed per bank: 4 × 8 KB = 32 KB
```

### 4.9 Alternative: 3-Page Configuration (5-Minute Sync, 5-Year Target)

```c
#define FLASH_BANK_SIZE          0x100000
#define EEPROM_SECTOR_OFFSETS    { 0x0F0000, 0x0F2000, 0x0F4000 }
#define PAGES_NUMBER             3          // odd page count supported
#define CYCLES_NUMBER            1
#define GUARD_PAGES_NUMBER       0
#define E3OF_YEARS_TARGET        5
// Flash consumed: 3 × 8 KB = 24 KB
// Computed: E3OF_MIN_SYNC_INTERVAL_SEC ≈ 207 sec (3.5 min) with 10 variables
// Verified: 5-min sync → 7.3 years; 3.5-min sync → 5.1 years
```

### 4.10 Example Configuration (PC Test Mock)

```c
#define FLASH_BANK_SIZE          0x100000
#define EEPROM_SECTOR_OFFSETS    { 0x000000, 0x002000 }
#define PAGES_NUMBER             2
#define CYCLES_NUMBER            1
#define GUARD_PAGES_NUMBER       0

#define E3OF_VARIABLES \
    { 0x0001, 4, 0 }, { 0x0002, 2, 4 }, { 0x0003, 1, 6 }

#define E3OF_VARIABLE_COUNT   3
#define E3OF_SHADOW_RAM_SIZE  7
// Mock: bank_base defaults to 0; offsets are treated as absolute in single-bank test mode
```

---

## 5. Address Mapping

### 5.1 Bank Detection

At init, the platform layer detects the active bank and computes the inactive bank base:

```c
uint32_t E3oF_DetectActiveBankBase(void);
uint32_t E3oF_DetectInactiveBankBase(void);
```

On STM32H5, the active bank is determined by checking which address range the current PC (program counter) or vector table falls into, or by reading `FLASH_OPTSR_CUR.SWAP_BANK`. The inactive bank is the other one:

```
inactive_bank_base = (active_bank_base == FLASH_BANK1_BASE)
                     ? FLASH_BANK2_BASE
                     : FLASH_BANK1_BASE;
```

### 5.2 Sector Address Resolution

Sector offsets (from `EEPROM_SECTOR_OFFSETS`) are resolved at init into a runtime table:

```c
uint32_t EEPROM_SectorAddresses[PAGES_NUMBER];

void E3oF_ResolveSectorAddresses(uint32_t inactive_bank_base) {
    const uint32_t offsets[] = EEPROM_SECTOR_OFFSETS;
    for (int i = 0; i < PAGES_NUMBER; i++) {
        EEPROM_SectorAddresses[i] = inactive_bank_base + offsets[i];
    }
}
```

### 5.3 Macros

```c
#define FLASH_PAGE_SIZE          8192
#define PAGE_ADDRESS(__PAGE__)   EEPROM_SectorAddresses[(__PAGE__)]
#define START_PAGE               0
#define PREVIOUS_PAGE(__PAGE__)  ((((__PAGE__) + PAGES_NUMBER - 1) % PAGES_NUMBER))
#define FOLLOWING_PAGE(__PAGE__) ((((__PAGE__) + 1) % PAGES_NUMBER))
```

### 5.4 Reverse Lookup

```c
uint32_t PAGE(uint32_t Address);
```

Platform-implemented. Returns logical page index, or `EE_NO_PAGE_FOUND`.

### 5.5 Mirror-Bank Address

For dual-bank mirroring during sync, the platform must also resolve the **active** bank's sector addresses:

```c
uint32_t E3oF_MirrorSectorAddress(uint8_t page_index);
// Returns: active_bank_base + EEPROM_SECTOR_OFFSETS[page_index]
// Used by E3oF_Sync to write the same element to both banks
```

---

## 6. Flash Interface Contract

Declared in `flash_interface.h`. Implemented by the platform layer.

### 6.1 Required Functions

```c
/**
 * @brief  Detect the Flash bank the firmware is executing from.
 * @return Base address of the active bank (e.g. 0x08000000 or 0x08100000)
 */
uint32_t FI_DetectActiveBankBase(void);

/**
 * @brief  Compute the inactive bank base.
 * @return Base address of the inactive bank
 */
uint32_t FI_DetectInactiveBankBase(void);

/**
 * @brief  Resolve sector offsets into physical addresses for the inactive bank.
 * @param  inactive_bank_base  Result from FI_DetectInactiveBankBase()
 * @param  addresses           [out] Array of PAGES_NUMBER physical addresses
 */
void FI_ResolveSectorAddresses(uint32_t inactive_bank_base, uint32_t* addresses);

/**
 * @brief  Get the mirror address for a page in the active bank.
 * @param  page_index  Logical page index (0..PAGES_NUMBER-1)
 * @return Physical address of the same sector offset in the active bank
 */
uint32_t FI_MirrorSectorAddress(uint8_t page_index);

/**
 * @brief  Program a 128-bit double-word into Flash.
 * @param  Address   Destination (128-bit aligned)
 * @param  Data      Pointer to 2×64-bit words (16 bytes)
 * @param  WriteType EE_SIMPLE_WRITE, EE_TRANSFER, EE_SET_PAGE, or EE_INIT_WRITE
 * @return EE_OK or EE_WRITE_ERROR
 */
EE_Status FI_WriteDoubleWord(uint32_t Address, uint64_t* Data, EE_Write_type WriteType);

/**
 * @brief  Erase one or more Flash pages (polling).
 * @param  Page     Logical page index
 * @param  NbPages  Number of consecutive logical pages
 * @return EE_OK or EE_ERASE_ERROR
 */
EE_Status FI_PageErase(uint32_t Page, uint16_t NbPages);

/**
 * @brief  Erase one or more Flash pages (interrupt-driven).
 */
EE_Status FI_PageErase_IT(uint32_t Page, uint16_t NbPages);

/**
 * @brief  Delete (zero-out) a corrupted Flash address.
 * @note   NMI-safe. No blocking, no HAL calls.
 */
EE_Status FI_DeleteCorruptedFlashAddress(uint32_t Address);

/**
 * @brief  Validate Flash bank configuration.
 */
EE_Status FI_CheckBankConfig(void);

/**
 * @brief  Flush CPU caches covering the EEPROM region.
 */
void FI_CacheFlush(void);
```

### 6.2 STM32H5 Implementation Guidance

The platform integrator implements `flash_interface.h` for the H5 using the STM32 HAL. This is original platform code — not adapted from X-CUBE-EEPROM.

- **FI_WriteDoubleWord:** Buffer two 64-bit halves into a local `uint64_t[2]`. On `EE_SET_PAGE`, duplicate the lower half into the upper half so the full 128-bit line carries the header marker. Program via `HAL_FLASH_Program(FLASH_TYPEPROGRAM_QUADWORD, ...)`.
- **FI_PageErase:** Derive sector number from the page's base address: `(Address - FLASH_BASE) / FLASH_SECTOR_SIZE`. Use `FLASH_TYPEERASE_SECTORS` with `HAL_FLASHEx_Erase`.
- **FI_CheckBankConfig:** Validate `FLASH_OPTR_DBANK` (dual-bank 64-bit mode required).
- **FI_CacheFlush:** No-op — the MPU configuration marks EEPROM sectors non-cacheable.
- **FI_DeleteCorruptedFlashAddress:** Raw register writes to the target address. No HAL calls (NMI-safe).

### 6.3 Mock Implementation (PC Testing)

- **FI_WriteDoubleWord:** memcpy 16 bytes into malloc'd sector RAM.
- **FI_PageErase:** memset sector RAM to 0xFF.
- **FI_CheckBankConfig:** Returns EE_OK.
- All others: trivial no-op or range-check.

---

## 7. API Specification

All functions are reentrant across different instances. A single instance must not be accessed concurrently.

### 7.1 Instance Lifecycle

```c
/**
 * @brief  Initialize an E3oF instance.
 * @param  inst       Pointer to caller-allocated instance
 * @param  eraseType  EE_FORCED_ERASE (cold boot) or EE_CONDITIONAL_ERASE (standby wakeup)
 * @return EE_OK on success
 * @note   Must be called once before any other API on this instance.
 */
EE_Status E3oF_Init(E3oF_Instance* inst, EE_Erase_type eraseType);

/**
 * @brief  Format (erase) all pages for an instance, discarding all data.
 * @return EE_OK on success
 */
EE_Status E3oF_Format(E3oF_Instance* inst, EE_Erase_type eraseType);
```

### 7.2 Read / Write

```c
/**
 * @brief  Read a variable's value.
 * @param  inst       Instance pointer
 * @param  virtAddr   Variable ID (1..E3OF_VARIABLE_COUNT, matching definition table)
 * @param  data       [out] Buffer to receive the value
 * @param  size       Size to read (must match the variable's defined size)
 * @retval EE_OK                      Value returned
 * @retval EE_NO_DATA                 Variable never written
 * @retval EE_INVALID_VIRTUALADDRESS  virtAddr not in definition table
 *
 * @note   If the variable has a pending (un-synced) write in shadow RAM,
 *         the shadow value is returned. Otherwise the latest committed
 *         Flash value is returned.
 */
EE_Status E3oF_Read(E3oF_Instance* inst, uint16_t virtAddr, uint8_t* data, uint8_t size);

/**
 * @brief  Write a variable's value (to shadow RAM only).
 * @param  inst       Instance pointer
 * @param  virtAddr   Variable ID
 * @param  data       Pointer to the value bytes
 * @param  size       Size in bytes (must match the variable's defined size)
 * @return EE_OK or EE_INVALID_VIRTUALADDRESS
 *
 * @note   This writes to shadow RAM and sets the written flag. It does NOT
 *         access Flash. Call E3oF_Sync() to commit to Flash.
 */
EE_Status E3oF_Write(E3oF_Instance* inst, uint16_t virtAddr, const uint8_t* data, uint8_t size);
```

### 7.3 Background Sync

```c
/**
 * @brief  Synchronize: commit all dirty shadow RAM entries to Flash.
 * @param  inst  Instance pointer
 * @return EE_OK, EE_CLEANUP_REQUIRED, or an error code
 *
 * @note   Call this periodically (e.g., from an RTOS task or main-loop tick).
 *         For each variable with its written flag set, one 16-byte element
 *         is programmed to Flash. If the element threshold is exceeded,
 *         a page transfer is triggered internally and EE_CLEANUP_REQUIRED
 *         is returned — the caller should then invoke E3oF_CleanUp().
 *
 *         This function is synchronous and may take ~90 µs per dirty variable
 *         (Flash quad-word program time). Do not call from an ISR.
 */
EE_Status E3oF_Sync(E3oF_Instance* inst);

/**
 * @brief  Query whether an instance has pending (un-synced) writes.
 * @return Number of variables with written flag set
 */
uint8_t E3oF_PendingWrites(E3oF_Instance* inst);
```

### 7.4 Cleanup

```c
EE_Status E3oF_CleanUp(E3oF_Instance* inst);       /**< Polling cleanup */
EE_Status E3oF_CleanUp_IT(E3oF_Instance* inst);    /**< Interrupt-driven cleanup */
```

`E3oF_CleanUp_IT` signals completion via a per-instance callback:

```c
void E3oF_EndOfCleanup_UserCallback(E3oF_Instance* inst);
```

### 7.5 Error Recovery

```c
EE_Status E3oF_DeleteCorruptedFlashAddress(E3oF_Instance* inst, uint32_t address);
```

### 7.6 Firmware Image Switch

```c
/**
 * @brief  Prepare for a firmware image switch (bank swap).
 * @param  inst  Instance pointer
 * @return EE_OK on success
 *
 * @note   Call before the host initiates a bank swap. This function:
 *         1. Calls E3oF_Sync to commit all dirty shadow RAM to Flash (inactive bank)
 *         2. Mirrors all committed elements to the active bank's EEPROM sectors
 *         3. Writes a swap marker so the incoming firmware detects the switch
 *
 *         After this returns EE_OK, the host may safely swap banks.
 *         The incoming firmware calls E3oF_Init normally — it will detect
 *         the swap marker and locate the mirrored data in its inactive bank.
 */
EE_Status E3oF_PrepareSwap(E3oF_Instance* inst);

/**
 * @brief  Query whether the instance was initialized after a firmware swap.
 * @return true if E3oF_Init detected a swap marker from the other bank
 * @note   Call after E3oF_Init to determine if this boot follows a bank swap.
 */
bool E3oF_WasSwapped(E3oF_Instance* inst);
```

**Swap sequence (running firmware → host → new firmware):**

```
[Before swap — firmware in Bank A]:
  E3oF_PrepareSwap(inst)     // sync dirty data, mirror all elements to Bank A, write marker

[Host swaps to Bank B]

[After swap — firmware in Bank B boots]:
  E3oF_Init(inst, EE_CONDITIONAL_ERASE)
  if (E3oF_WasSwapped(inst)) {
      // Data was mirrored from previous run; populate shadow RAM from inactive bank (Bank A)
  }
  // Normal operation continues; E3oF now uses sectors in Bank A (inactive)
```

### 7.7 Return Code Handling

```c
EE_Status s = E3oF_Write(&g_eeprom, 1, &val, 4);
// s is EE_OK (shadow RAM always succeeds for valid addresses)

s = E3oF_Sync(&g_eeprom);
if ((s & EE_STATUSMASK_CLEANUP) == EE_CLEANUP_REQUIRED) {
    E3oF_CleanUp(&g_eeprom);
} else if (s != EE_OK) {
    // handle Flash error
}
```

---

## 8. Build System

### 8.1 CMake + Ninja

CMake ≥ 3.21, C11 required (`target_compile_features(... c_std_11)`).

### 8.2 Build Targets

```
e3of_core           Static library. Platform-independent engine + CRC.
                    Sources: e3of.c, e3of_crc.c
                    Headers: e3of.h, e3of_types.h, flash_interface.h
                    Requires: e3of_conf.h from build config

e3of_platform_h5    Static library. STM32H5 flash interface.
                    Sources: flash_interface_h5.c
                    Depends: STM32H5 HAL
                    Defines: STM32H563xx, USE_HAL_DRIVER

e3of_platform_mock  Static library. RAM-backed mock for PC testing.
                    Sources: flash_interface_mock.c
                    No dependencies.

e3of_test           Executable. Links e3of_core + e3of_platform_mock.
                    Sources: test/*.c

doc                 Doxygen HTML output.
```

### 8.3 Directory Layout

```
e3of/
├── CMakeLists.txt
├── cmake/
│   ├── arm-none-eabi.cmake
│   └── e3of-config.cmake.in
├── core/
│   ├── CMakeLists.txt
│   ├── e3of.c
│   ├── e3of.h
│   ├── e3of_types.h
│   ├── e3of_crc.c
│   └── flash_interface.h
├── platform/
│   ├── stm32h5/
│   │   ├── CMakeLists.txt
│   │   └── flash_interface_h5.c
│   └── mock/
│       ├── CMakeLists.txt
│       └── flash_interface_mock.c
├── test/
│   ├── CMakeLists.txt
│   ├── test_main.c
│   ├── test_init.c
│   ├── test_readwrite.c
│   ├── test_sync.c
│   ├── test_cleanup.c
│   ├── test_powerloss.c
│   ├── test_multi_instance.c
│   └── test_bankswap.c
├── config/
│   ├── e3of_conf_h5.h
│   └── e3of_conf_test.h
└── doc/
    └── Doxyfile
```

### 8.4 Build Commands

```sh
# STM32H5
cmake -B build/h5 -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
  -DPLATFORM=stm32h5
ninja -C build/h5 e3of_core e3of_platform_h5

# Native test
cmake -B build/test -G Ninja -DPLATFORM=mock
ninja -C build/test e3of_test
./build/test/e3of_test

# Documentation
ninja -C build/test doc
```

---

## 9. Doxygen Documentation

Every public header must carry Doxygen `/** ... */` comments on:
- File-level `@file` with `@brief`
- All `typedef`s, `enum`s, `#define` macros
- All public function declarations
- The `E3oF_Instance` struct members (documented in the source file)

All `@param`, `@retval`, `@note` tags required on functions.

```cmake
find_package(Doxygen)
doxygen_add_docs(doc core/ platform/ doc/Doxyfile)
```

---

## 10. Operational Flows

### 10.1 Cold Boot

```
Power-On Reset
  → E3oF_Init(inst, EE_FORCED_ERASE)
      → FI_CheckBankConfig()
      → Scan page headers across sector array
      → Erase any page not in ERASED state
      → Create ACTIVE page at logical page 0
      → Clear shadow RAM, clear all written flags
      → inst→address_next_write = PAGE_ADDRESS(0) + 64
  → Ready
```

### 10.2 Standby Wakeup

```
  → E3oF_Init(inst, EE_CONDITIONAL_ERASE)
      → Scan pages, preserve existing data
      → Find current ACTIVE page, restore write pointer
      → Populate shadow RAM from latest Flash elements
      → Clear all written flags
  → Ready with prior data in shadow RAM
```

### 10.3 Write + Sync

```
E3oF_Write(inst, addr, data, size)
  → Look up variable definition by addr
  → memcpy data → inst→shadow_ram[def.offset .. def.offset+size-1]
  → Set inst→written_flags bit for this variable
  → Return EE_OK

E3oF_Sync(inst)
  → For each variable with written_flags set:
      Build 128-bit element: [shadow_data(12) | CRC-16(2) | VirtAddr(2)]
      // Write to inactive bank (primary)
      FI_WriteDoubleWord(inst→address_next_write, element, EE_SIMPLE_WRITE)
      inst→address_next_write += 16
      inst→nb_written_elements++
      Clear written_flags bit
  → If inst→nb_written_elements ≥ NB_MAX_WRITTEN_ELEMENTS:
      Trigger internal page transfer
      Return EE_CLEANUP_REQUIRED
  → Return EE_OK
```

### 10.4 Read

```
E3oF_Read(inst, addr, data, size)
  → Look up variable definition
  → If written_flags bit set for this variable:
      memcpy data ← inst→shadow_ram[def.offset .. def.offset+size-1]
      Return EE_OK
  → Else:
      Walk pages in reverse chronological order
      Match VirtAddr, verify CRC
      Extract data bytes from element
      If found: return EE_OK
      If not found: return EE_NO_DATA
```

### 10.5 Cleanup

```
E3oF_CleanUp(inst)
  → Find ACTIVE + VALID pages
  → Mark ERASED page as RECEIVE
  → For each variable (all defined, not just dirty):
        Find latest Flash element
        Write to RECEIVE page
  → Mark RECEIVE → ACTIVE
  → Mark old pages → ERASING
  → FI_PageErase ERASING pages (ping-pong, inactive bank only)
  → Return EE_OK
```

### 10.6 Firmware Image Switch

```
E3oF_PrepareSwap(inst)
  → E3oF_Sync(inst)                         // commit all dirty shadow RAM → inactive bank Flash
  → For each committed element in inactive bank:
        FI_WriteDoubleWord(mirror_addr, ...) // mirror to active bank's EEPROM sectors
  → Write swap marker to reserved location   // detectable by incoming firmware
  → Return EE_OK

[Host performs bank swap — firmware reboots from other bank]

E3oF_Init(inst, EE_CONDITIONAL_ERASE)
  → FI_DetectActiveBankBase()
  → FI_DetectInactiveBankBase()              // now the PREVIOUS active bank
  → FI_ResolveSectorAddresses(inactive_base) // EEPROM is now in the new inactive bank
  → Scan for swap marker in inactive bank
  → If marker found:
        Populate shadow RAM from mirrored data in inactive bank
        Clear swap marker
  → Normal init proceeds (find ACTIVE page, etc.)
  → Ready
```

---

## 11. Non-Functional Requirements

### 11.1 Endurance

**Base capacity.** With 508 elements per page and `PAGES_NUMBER` pages:

```
NB_MAX_WRITTEN_ELEMENTS = (508 × PAGES_NUMBER) / 2
Lifetime element writes   = CYCLES_NUMBER × 10,000 × NB_MAX_WRITTEN_ELEMENTS
                           = CYCLES_NUMBER × 10,000 × 508 × PAGES_NUMBER / 2
```

Endurance scales **linearly** with both `PAGES_NUMBER` and `CYCLES_NUMBER`. Doubling pages doubles the lifetime. Adding 1 page adds 1× to lifetime. Odd page counts are supported — the erase-group logic handles any remainder.

```
Lifetime(years) ∝ PAGES_NUMBER × CYCLES_NUMBER / sync_rate
```

**Write-coalescing effect.** Shadow RAM decouples application writes from Flash programs. If a variable is written N times between `E3oF_Sync` calls, only one Flash element is consumed. The effective Flash write rate is determined by the sync interval, not the application write rate.

**Worked example: 256 bytes data, CYCLES_NUMBER = 1.**

64 bytes of variable data updated at 1-second intervals, packed into ~10 variables (10 elements per sync). Remaining variables are on-demand (negligible).

Lifetime vs. sync interval vs. page count:

| Sync Interval | Elements/Day | 2 Pages | 3 Pages | 5 Pages | Meets 5-Yr w/ 2 Pages? |
|---|---|---|---|---|---|
| 1 sec | 864,000 | 5.9 days | 8.8 days | 14.7 days | No |
| 10 sec | 86,400 | 59 days | 88 days | 147 days | No |
| 1 min | 14,400 | 0.97 yr | 1.46 yr | 2.4 yr | No |
| 5 min | 2,880 | 4.8 yr | 7.3 yr | 12.2 yr | Marginal w/ 2, **Yes w/ 3+** |
| **10 min** | **1,440** | **9.7 yr** | **14.6 yr** | **24.3 yr** | **Yes** |
| 1 hour | 240 | 58 yr | 87 yr | 145 yr | Yes |

Each additional page contributes **~0.24 yr** of lifetime per page at 1-min sync, or **~4.8 yr** at 5-min sync, proportionally. The relationship is linear.

**If a 1-minute sync interval is required** (e.g., for power-loss safety), increase `PAGES_NUMBER` directly rather than multiplying CYCLES_NUMBER — each page adds equal endurance at lower Flash cost than doubling CYCLES_NUMBER:

| Configuration | PAGES_NUMBER | Flash Used | Lifetime at 1-Min Sync | Meets 5-Year? |
|---|---|---|---|---|
| Base | 2 | 16 KB | 0.97 years | No |
| +3 pages | 5 | 40 KB | 2.4 years | No |
| +9 pages | 11 | 88 KB | 5.3 years | **Yes** |
| +19 pages | 21 | 168 KB | 10.2 years | Yes |

**Recommendation for 5-year target:**
- 2 pages + 10-minute sync interval (16 KB, simplest)
- 3 pages + 5-minute sync interval (24 KB, safety margin)
- 11 pages + 1-minute sync interval (88 KB, minimal power-loss window)

The on-demand writes are negligible — even hundreds per day add less than 0.1% to the element consumption rate.

### 11.2 Performance

| Operation | STM32H5 | PC Mock |
|---|---|---|
| `E3oF_Write` (4 bytes) | ~1 µs (memcpy) | ~0.1 µs |
| `E3oF_Sync` (per dirty var) | ~90 µs (Flash quad-word program) | ~1 µs |
| `E3oF_Read` (clean, cached) | ~50 µs | ~1 µs |
| `E3oF_Read` (dirty, from shadow) | ~1 µs | ~0.1 µs |
| `E3oF_Init` (conditional) | < 1 ms | < 1 ms |
| `E3oF_Init` (forced erase) | ~100 ms/page | ~1 ms |
| `E3oF_CleanUp` | 50–200 ms | ~5 ms |

### 11.3 Power-Loss Safety

- Shadow RAM is volatile — un-synced writes are lost on power-down
- Once `E3oF_Sync` completes, data is in Flash with full power-loss protection
- Page state machine is monotonic — incomplete transfer leaves valid prior state
- Sync writes are single quad-word programs; corruption window is ~90 µs

### 11.4 Memory Footprint (Per Instance)

| Component | RAM | Notes |
|---|---|---|
| `E3oF_Instance` struct | ~320 bytes | Includes 256-byte shadow RAM + bitmask + bank state + mirror table |
| Sector address tables | 8 × PAGES_NUMBER | Both inactive + active bank addresses (resolved at init) |
| **Total per instance** | **~320 bytes** | |
| Core engine + CRC (code) | ~4 KB Flash | Shared across instances |

### 11.5 Multi-Instance Properties

- Instances are independent: one can sync while another is idle
- Instances must not share Flash sectors
- Concurrent `E3oF_Sync` on different instances is safe provided the Flash peripheral is not shared (sequential access)
- Concurrent `E3oF_Read`/`E3oF_Write` on different instances is fully safe (RAM-only operations)

---

## 12. Constraints & Limitations

- **128-bit aligned writes only.** The H5 Flash controller requires quad-word alignment for all programs.
- **All sectors must be 8 KB** (uniform `FLASH_PAGE_SIZE` across all pages of all instances).
- **PAGES_NUMBER supports odd values** (e.g., 3, 5, 7). Erase grouping handles the remainder — e.g., 3 pages split as group of 2 + group of 1 during ping-pong erase.
- **Shadow RAM is volatile.** Data written but not synced is lost on reset/power-down. Application must call `E3oF_Sync` before entering low-power states.
- **Maximum 256 bytes total variable data per instance.**
- **Maximum variable size 12 bytes** (one 16-byte element stores one variable).
- **Compile-time configuration only.** Variable table, sector list, page count are constants.
- **No concurrent access to a single instance.** Caller serializes access per instance.
- **Virtual addresses 0x0000 and 0xFFFF reserved.**
- **Dual-bank 64-bit mode required** for STM32H5.
- **MPU mandatory on H5** — all EEPROM sectors must be non-cacheable.
- **No TrustZone.** Single-world operation.

---

## 13. Error Codes

| Code | Name | Description |
|---|---|---|
| `0x00` | `EE_OK` | Success |
| `0x01` | `EE_ERASE_ERROR` | Flash page erase failed |
| `0x02` | `EE_WRITE_ERROR` | Flash program failed |
| `0x03` | `EE_ERROR_NOACTIVE_PAGE` | No ACTIVE page at init |
| `0x04` | `EE_ERROR_NOERASE_PAGE` | No erasable page during cleanup |
| `0x05` | `EE_ERROR_NOERASING_PAGE` | No ERASING page during cleanup |
| `0x06` | `EE_ERROR_NOACTIVE_NORECEIVE_NOVALID_PAGE` | Corrupt page state |
| `0x07` | `EE_NO_DATA` | Variable never committed to Flash |
| `0x08` | `EE_INVALID_VIRTUALADDRESS` | virtAddr not in variable definition table |
| `0x09` | `EE_INVALID_PAGE` | Page index out of range |
| `0x0A` | `EE_INVALID_PAGE_SEQUENCE` | Page state order invalid |
| `0x0B` | `EE_INVALID_ELEMENT` | CRC mismatch |
| `0x0C` | `EE_TRANSFER_ERROR` | Transfer during cleanup failed |
| `0x0D` | `EE_DELETE_ERROR` | ECCD delete failed |
| `0x0E` | `EE_INVALID_BANK_CFG` | Not dual-bank 64-bit mode |
| `0x100` | `EE_CLEANUP_REQUIRED` | Page transfer needed after sync |

---

## 14. Acceptance Criteria

### 14.1 Functional (STM32H5)

- [ ] `E3oF_Init(EE_FORCED_ERASE)` succeeds on cold boot, resolves bank-relative addresses correctly
- [ ] `E3oF_Init(EE_CONDITIONAL_ERASE)` preserves committed data after standby
- [ ] `E3oF_Write` returns immediately (no Flash access, ~1 µs)
- [ ] `E3oF_Read` returns shadow RAM value for dirty variables
- [ ] `E3oF_Read` returns Flash value for clean variables
- [ ] `E3oF_Sync` commits dirty variables to inactive bank; written flags cleared
- [ ] `E3oF_Sync` returns `EE_CLEANUP_REQUIRED` at element threshold
- [ ] `E3oF_CleanUp` completes page transfer + erase (inactive bank only)
- [ ] `E3oF_CleanUp_IT` fires `E3oF_EndOfCleanup_UserCallback`
- [ ] Write-coalescing: 5 writes to same variable between syncs produce 1 Flash element
- [ ] Power-loss during sync: prior committed data survives
- [ ] Same firmware image runs correctly from either bank (sector addresses resolve to correct bank)

### 14.2 Dual-Bank Firmware Swap

- [ ] `FI_DetectActiveBankBase` correctly identifies the running bank
- [ ] `FI_DetectInactiveBankBase` returns the opposite bank
- [ ] Sector addresses resolve correctly: `inactive_bank_base + offset[N]`
- [ ] `E3oF_PrepareSwap` mirrors all data to the active bank's EEPROM sectors
- [ ] After swap + `E3oF_Init`, all variable values are intact
- [ ] `E3oF_WasSwapped` returns true after a swap, false on normal cold boot
- [ ] Shadow RAM is correctly populated from mirrored data after swap
- [ ] Swap from Bank A→B and Bank B→A both work
- [ ] Power-loss during `E3oF_PrepareSwap`: recovery on next init

### 14.3 Multi-Instance

- [ ] Two instances with disjoint sector sets operate independently
- [ ] `E3oF_Write` on instance A does not affect instance B
- [ ] `E3oF_Sync` on instance A does not affect instance B's shadow RAM
- [ ] `E3oF_Format` on one instance leaves the other intact

### 14.3 Native PC Test

- [ ] All functional tests pass on dev PC with mock backend
- [ ] `e3of_test` returns 0 on success
- [ ] CRC-16 matches known vectors
- [ ] Power-loss simulation: mock can inject failure mid-sync, recovery verified
- [ ] Multi-instance isolation verified

### 14.5 Build

- [ ] `cmake -DPLATFORM=stm32h5` builds `libe3of_core.a` + `libe3of_platform_h5.a`
- [ ] `cmake -DPLATFORM=mock` builds `libe3of_core.a` + `libe3of_platform_mock.a` + `e3of_test`
- [ ] Zero warnings with `-Wall -Wextra` on GCC/Clang in C11 mode
- [ ] `ninja doc` generates Doxygen HTML without warnings

### 14.6 Endurance Guarantee

- [ ] `E3OF_MIN_SYNC_INTERVAL_SEC` computes correctly for given PAGES_NUMBER, CYCLES_NUMBER, VARIABLE_COUNT
- [ ] `_Static_assert(APP_SYNC_PERIOD_SEC >= E3OF_MIN_SYNC_INTERVAL_SEC)` compiles (application enforces constraint)
- [ ] Endurance math verified: lifetime element writes = `CYCLES × 10K × 508 × PAGES / 2`

---

## 15. References

| Document | Title | Role |
|---|---|---|
| AN4894 | How to use EEPROM emulation on STM32 MCUs | Design reference — page state machine, element layout, wear-leveling concepts |
| RM0481 | STM32H563/573 Reference Manual | Hardware reference — Flash controller, sector layout, ECCD |
| DS14428 | STM32H563 Datasheet | Electrical characteristics, endurance ratings |
| X-CUBE-EEPROM v8.0.0 | STM32Cube Expansion Package for EEPROM Emulation | Conceptual reference only — no code reused, will be removed from repo |

---

## Appendix A: Glossary

| Term | Definition |
|---|---|
| **Element** | One Flash word: 12 bytes data + 2 bytes CRC + 2 bytes VirtAddr = 16 bytes |
| **Page** | One 8 KB Flash sector holding 508 elements |
| **Shadow RAM** | Per-instance RAM buffer (≤ 256 bytes) that holds current variable values |
| **Written flag** | Per-variable bit indicating the shadow RAM value is newer than Flash |
| **Sync** | Background operation that commits dirty shadow RAM entries to Flash |
| **Cleanup** | Page transfer + physical erase of old pages |
| **Instance** | An independent E3oF context with its own sectors, shadow RAM, and state |
| **ECCD** | Error Correction Code Detection — hardware Flash bit-error detection |
| **NMI** | Non-Maskable Interrupt |

---

## Appendix B: Design Decisions Summary

| Decision | Rationale |
|---|---|
| Clean-room implementation | No code reused from X-CUBE-EEPROM; zero dependency risk; full ownership of all source |
| Bank-relative sector offsets | Same firmware image runs from either bank; offsets + runtime bank base = physical address |
| E3oF operates in inactive bank | EEPROM sectors never overlap the executing firmware; both bank images are identical |
| Mirror-on-swap protocol | `E3oF_PrepareSwap` mirrors all data to active bank before host swaps; incoming firmware finds data ready |
| Shadow RAM + background sync | Decouples write latency from Flash program time; enables write-coalescing; reduces Flash wear |
| Written flag at element granularity | Each variable maps to one Flash element; partial sync adds complexity with no benefit |
| 12-byte data per element | Fills the 128-bit Flash word efficiently (12 data + 2 CRC + 2 addr = 16 bytes) |
| Byte-oriented API (`E3oF_Read`/`E3oF_Write` with size) | Single function for all variable widths; simpler than 8/16/32/96-bit per-size APIs |
| Variable definition table instead of `NB_OF_VARIABLES` | Each variable has a size and shadow RAM offset; enables mixed-size variables per instance |
| 256-byte shadow RAM cap | Bounds RAM consumption; sufficient for typical EEPROM use cases (config, calibration) |
| Multi-instance with opaque struct | Enables independent EEPROM pools; caller allocates; no global state |
| Sector offset array (not absolute) | Decouples configuration from which bank is active; same config works for both banks |
| Portable software CRC-16 | Removes HAL dependency from core; enables PC testing |
| Flash interface as external contract | Core is platform-independent; same code on H5 and PC |
| C11 | `_Static_assert`, anonymous unions, `_Alignas`; widely supported by embedded and host toolchains |
