# E3oF — EEPROM Emulator on FLASH

Multi-instance, platform-independent embedded C module that emulates EEPROM using on-chip Flash memory. Variables are identified by 16-bit addresses (1–12 bytes each). Writes go to per-instance shadow RAM and are committed to Flash by a background `E3oF_Sync()` task.

**Target:** STM32H563 (Cortex-M33, 2 MB dual-bank Flash)  
**Language:** C11  
**Build:** CMake 3.21+ / Ninja / MinGW Makefiles  
**Reference:** AN4894 / X-CUBE-EEPROM concepts (clean-room — no code reused)

## Quick Start

### PC build & test (mock Flash backend)

```sh
cd e3of
cmake -B build/test -G "MinGW Makefiles" -DPLATFORM=mock
cmake --build build/test
./build/test/test/e3of_test
```

### STM32H5 production build

```sh
cmake -B build/h5 -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake \
  -DPLATFORM=stm32h5
ninja -C build/h5 e3of_core e3of_platform_h5
```

## Architecture

```
Application
  └─ E3oF_Init / E3oF_Read / E3oF_Write / E3oF_Sync
       └─ E3oF Core (e3of.c) — page state machine, shadow RAM, wear-leveling
            └─ Flash Interface (flash_interface.h) — platform abstraction
                 ├─ flash_interface_mock.c  (PC testing, RAM-backed)
                 └─ flash_interface_h5.c    (STM32H5, HAL-based)
```

## Key Features

- **Shadow RAM** — writes are fast RAM copies; `E3oF_Sync()` defers Flash program
- **Write coalescing** — multiple writes to the same variable between syncs produce one Flash element
- **Wear-leveling** — multi-page circular buffer with configurable endurance
- **CRC-16** — portable software CRC protects every Flash element
- **Power-loss safe** — page-header state machine with recovery on next init
- **Dual-bank firmware** — bank-relative sector offsets; `E3oF_PrepareSwap` mirrors data before image switch
- **Multi-instance** — independent pools of EEPROM variables
- **PC-testable** — full off-target testing with RAM-backed mock Flash

## API

```c
E3oF_Instance g_eeprom;

// Lifecycle
EE_Status E3oF_Init(E3oF_Instance* inst, EE_Erase_type eraseType);
EE_Status E3oF_Format(E3oF_Instance* inst, EE_Erase_type eraseType);

// Read / Write (byte-oriented, 1–12 bytes per variable)
EE_Status E3oF_Read(E3oF_Instance* inst, uint16_t virtAddr, uint8_t* data, uint8_t size);
EE_Status E3oF_Write(E3oF_Instance* inst, uint16_t virtAddr, const uint8_t* data, uint8_t size);

// Background sync
EE_Status E3oF_Sync(E3oF_Instance* inst);
uint8_t   E3oF_PendingWrites(E3oF_Instance* inst);

// Cleanup (page transfer + erase)
EE_Status E3oF_CleanUp(E3oF_Instance* inst);
EE_Status E3oF_CleanUp_IT(E3oF_Instance* inst);

// Firmware image switch
EE_Status E3oF_PrepareSwap(E3oF_Instance* inst);
bool      E3oF_WasSwapped(E3oF_Instance* inst);
```

## Configuration

All parameters are compile-time constants in `e3of_conf.h`:

| Parameter | Description |
|---|---|
| `EEPROM_SECTOR_OFFSETS` | Bank-relative Flash sector offsets |
| `PAGES_NUMBER` | Number of EEPROM pages (≥ 2, any value) |
| `CYCLES_NUMBER` | Endurance multiplier (1 = 10K erase cycles/page) |
| `E3OF_VARIABLES` | Per-variable definition: `{VirtAddr, size, shadow_offset}` |
| `E3OF_VARIABLE_COUNT` | Number of variables (1–255) |
| `E3OF_SHADOW_RAM_SIZE` | Total shadow RAM bytes (≤ 256) |
| `E3OF_YEARS_TARGET` | Design endurance target in years |

See `config/e3of_conf_test.h` and `config/e3of_conf_h5.h` for examples.

## Element Layout (128-bit Flash)

```
Bits [127:32]     Bits [31:16]     Bits [15:0]
┌────────────────┬────────────────┬──────────┐
│ Data (12 bytes)│ CRC-16         │ VirtAddr │
└────────────────┴────────────────┴──────────┘
```

One element = one Flash quad-word (16 bytes). Each 8 KB page holds 508 elements.

## Porting Guide

To bring E3oF to a new MCU, implement the 11 functions declared in `core/flash_interface.h`. Two reference implementations exist:

| File | Platform | Notes |
|---|---|---|
| `platform/mock/flash_interface_mock.c` | PC (GCC/Clang/MSVC) | RAM-backed, no dependencies. Simplest reference. |
| `platform/stm32h5/flash_interface_h5.c` | STM32H563 | Uses STM32 HAL. 128-bit quad-word Flash. |

### Required Functions

```c
#include "flash_interface.h"

// --- Bank detection (dual-bank only; single-bank can return 0) ---

uint32_t FI_DetectActiveBankBase(void);
uint32_t FI_DetectInactiveBankBase(void);

// --- Sector address resolution ---

void     FI_ResolveSectorAddresses(uint32_t inactive_bank_base, uint32_t* addresses);
uint32_t FI_MirrorSectorAddress(uint8_t page_index);

// --- Flash read / program / erase ---

void      FI_ReadElement(uint32_t Address, uint8_t* buffer, uint16_t size);
EE_Status FI_WriteDoubleWord(uint32_t Address, uint64_t* Data, EE_Write_type WriteType);
EE_Status FI_PageErase(uint32_t Page, uint16_t NbPages);
EE_Status FI_PageErase_IT(uint32_t Page, uint16_t NbPages);

// --- Error recovery (NMI-safe) ---

EE_Status FI_DeleteCorruptedFlashAddress(uint32_t Address);

// --- Validation & cache ---

EE_Status FI_CheckBankConfig(void);
void      FI_CacheFlush(void);
```

### Implementation Notes

**`FI_WriteDoubleWord`** — Programs a 128-bit (16-byte) quad-word. When `WriteType == EE_SET_PAGE`, duplicate the first `uint64_t` into both halves so the full Flash line carries the page-header marker `0xAAAAAAAAAAAAAAAA`. On STM32H5 this is `HAL_FLASH_Program(FLASH_TYPEPROGRAM_QUADWORD, ...)`.

**`FI_ReadElement`** — On real hardware this is a direct memory read (Flash is memory-mapped). On a mock, translate the address through your backing store.

**`FI_PageErase` / `FI_PageErase_IT`** — Erase one or more logical pages by index. `NbPages` can be > 1 (ping-pong erase groups). Map the logical page index to the physical sector using the config's `EEPROM_SECTOR_OFFSETS` and the runtime bank base.

**`FI_DeleteCorruptedFlashAddress`** — Must be callable from NMI context. No blocking, no HAL calls. Direct register writes to zero out the corrupted 128-bit line.

**`FI_CheckBankConfig`** — Validate hardware configuration. On STM32H5 this checks that dual-bank 64-bit mode (`FLASH_OPTR_DBANK`) is active. Return `EE_OK` or `EE_INVALID_BANK_CFG`.

**`FI_CacheFlush`** — On platforms with D-Cache, clean/invalidate the range covering EEPROM sectors. On STM32H5 this is a no-op (MPU marks the region non-cacheable).

**`FI_DetectActiveBankBase`** — On dual-bank MCUs, determine which bank the firmware is executing from (check PC range, vector table location, or option bytes). On single-bank MCUs, return 0 and resolve sector addresses as absolute.

### Porting Checklist

1. Copy `platform/mock/` as a starting template
2. Implement `FI_WriteDoubleWord` for your Flash controller
3. Implement `FI_PageErase` / `FI_PageErase_IT` using your HAL
4. Implement `FI_ReadElement` (direct memcpy on most platforms)
5. Implement bank detection (or stub to 0 for single-bank)
6. Wire up `FI_DeleteCorruptedFlashAddress` for ECC recovery
7. Validate config with `FI_CheckBankConfig`
8. Create a `platform/<your_mcu>/CMakeLists.txt`
9. Add a config header in `config/e3of_conf_<your_mcu>.h`
10. Build and run the test suite with `-DPLATFORM=mock` first, then port the tests

## Directory Layout

```
e3of/
├── CMakeLists.txt
├── cmake/                  # Toolchain & package config
├── core/                   # Platform-independent engine + CRC
├── platform/
│   ├── mock/               # RAM-backed Flash (PC testing)
│   └── stm32h5/            # STM32H5 HAL implementation
├── config/                 # Example configurations
├── test/                   # PC test suite (13 tests)
└── doc/                    # Doxygen config
```

## License & Attribution

Clean-room implementation. Design informed by AN4894 and X-CUBE-EEPROM v8.0.0, but contains zero code from that package — no includes, no linking, no shared source.
