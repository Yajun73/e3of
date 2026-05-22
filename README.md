# E3oF — EEPROM Emulator on FLASH

Multi-instance, platform-independent embedded C module that emulates EEPROM using on-chip Flash memory. Virtual addresses form a continuous byte-addressed EEPROM space. Writes go to per-instance shadow RAM and are committed to Flash by a background `E3oF_Sync()` task.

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

After `E3oF_Init()` restores the instance state, the application-facing API is a RAM-facing interface: `E3oF_Read()` returns bytes from shadow RAM, and `E3oF_Write()` updates shadow RAM plus dirty flags. Flash persistence is handled outside the foreground user path by a periodic scheduler task, which depends on a low-level Flash controller and the selected platform backend.

```mermaid
flowchart TB
    App["Application / Firmware<br/>owns E3oF_Instance, shadow RAM,<br/>dirty flags, sector offsets"]
    Scheduler["RTC-style scheduler<br/>periodically runs persistence work"]

    API["Public API<br/>core/e3of.h<br/>Init / Read / Write / Sync<br/>CleanUp / PrepareSwap"]
    Types["Public Types<br/>core/e3of_types.h<br/>E3oF_Config, EE_Status,<br/>page/write/erase enums"]

    Core["Core Engine<br/>core/e3of.c"]
    Inst["Instance State<br/>core/e3of_instance.h<br/>active page, write pointer,<br/>bank bases, resolved sectors"]
    Shadow["Shadow RAM + Dirty Bitset<br/>caller-owned buffers"]
    SyncTask["Background Sync Task<br/>coalesces dirty bytes,<br/>transfers pages, requests cleanup"]
    Element["Flash Element Layer<br/>16 bytes:<br/>VirtAddr + CRC16 + 12-byte payload"]
    PageSM["Page State Machine<br/>ERASED -> RECEIVE -> ACTIVE<br/>VALID -> ERASING"]
    CRC["CRC-16-ARC<br/>core/e3of_crc.c"]

    Controller["Low-Level Flash Controller<br/>serializes MCU Flash program / erase work"]
    FI["Flash Interface Contract<br/>core/flash_interface.h<br/>FI_Detect*, FI_ReadElement,<br/>FI_WriteDoubleWord, FI_PageErase"]

    Mock["Mock Backend<br/>platform/mock<br/>RAM-backed Flash for PC tests"]
    H5["STM32H5 Backend<br/>platform/stm32h5<br/>HAL / physical Flash"]

    Inactive["Inactive Bank EEPROM Sectors<br/>normal committed data"]
    Active["Active Bank Mirror Sectors<br/>used by PrepareSwap"]
    Config["Build + Config<br/>CMake PLATFORM<br/>config/e3of_conf_test.h<br/>config/e3of_conf_h5.h"]
    Tests["Test Suite<br/>test/*<br/>core + mock backend"]

    App --> API
    API --> Types
    API --> Core
    API --> Shadow
    Scheduler --> SyncTask

    Config --> Core
    Config --> FI

    Core --> Inst
    Core --> Shadow
    SyncTask --> Core
    SyncTask --> Shadow
    Core --> Element
    Element --> CRC
    Core --> PageSM

    Core --> Controller
    Controller --> FI
    FI --> Mock
    FI --> H5

    Mock --> Inactive
    H5 --> Inactive
    H5 --> Active
    Core --> Active

    Tests --> API
    Tests --> Mock
```

### Runtime Data Flow

```mermaid
flowchart LR
    Init["E3oF_Init"] --> Restore["restore latest Flash data<br/>into shadow RAM"]
    Restore --> Shadow["Shadow RAM"]

    Read["E3oF_Read"] --> Shadow
    Shadow --> Return["return EEPROM bytes"]

    Write["E3oF_Write"] --> Shadow["Shadow RAM"]
    Write --> Flags["Dirty flags"]

    Scheduler["RTC-style scheduler tick"] --> Task["background sync task"]
    Flags --> Task
    Task --> Sync["E3oF_Sync"]
    Sync --> Threshold{"page threshold reached?"}
    Threshold -->|no| Blocks["coalesce dirty bytes<br/>into 12-byte blocks"]
    Threshold -->|yes| Transfer["pages_transfer"]
    Blocks --> Element["build element + CRC"]
    Element --> Controller["low-level Flash controller"]
    Controller --> Program["FI_WriteDoubleWord"]
    Program --> Inactive["inactive-bank EEPROM page"]

    Transfer --> PageSM["RECEIVE -> ACTIVE<br/>old pages -> ERASING"]
    PageSM --> Cleanup["E3oF_CleanUp / IT"]
    Cleanup --> Controller
    Controller --> Erase["FI_PageErase"]

    Swap["E3oF_PrepareSwap"] --> Sync
    Swap --> Mirror["copy active/valid elements<br/>to active-bank mirror"]
    Mirror --> Marker["write swap marker"]
```

### Background Sync Task State Machine

```mermaid
stateDiagram-v2
    [*] --> INIT_RESTORE
    INIT_RESTORE: Init restore
    INIT_RESTORE --> IDLE: shadow RAM populated

    IDLE: Idle
    IDLE --> DIRTY_PENDING: E3oF_Write sets dirty flags

    DIRTY_PENDING: Dirty pending
    DIRTY_PENDING --> BUILD_ELEMENT: scheduler tick and controller ready
    DIRTY_PENDING --> WAIT_FLASH: controller busy

    BUILD_ELEMENT: Build 12-byte block element + CRC
    BUILD_ELEMENT --> PROGRAM_ELEMENT

    PROGRAM_ELEMENT: Program inactive-bank Flash element
    PROGRAM_ELEMENT --> DIRTY_PENDING: more dirty blocks
    PROGRAM_ELEMENT --> PAGE_TRANSFER: page threshold reached
    PROGRAM_ELEMENT --> IDLE: no pending dirty blocks
    PROGRAM_ELEMENT --> FLASH_ERROR: program failed

    PAGE_TRANSFER: Transfer latest blocks to RECEIVE page
    PAGE_TRANSFER --> CLEANUP_REQUIRED: new ACTIVE page promoted
    PAGE_TRANSFER --> FLASH_ERROR: transfer failed

    CLEANUP_REQUIRED: Cleanup required
    CLEANUP_REQUIRED --> ERASE_OLD_PAGES: scheduler grants erase window

    ERASE_OLD_PAGES: Erase ERASING pages
    ERASE_OLD_PAGES --> IDLE: erase complete
    ERASE_OLD_PAGES --> WAIT_FLASH: controller busy
    ERASE_OLD_PAGES --> FLASH_ERROR: erase failed

    WAIT_FLASH: Wait for low-level Flash controller
    WAIT_FLASH --> DIRTY_PENDING: retry next tick

    FLASH_ERROR: Surface EE_Status error
    FLASH_ERROR --> IDLE: caller handles / retries
```

## Key Features

- **Shadow RAM** — writes are fast RAM copies; `E3oF_Sync()` defers Flash program
- **Write coalescing** — multiple writes in the same 12-byte block between syncs produce one Flash element
- **Wear-leveling** — multi-page circular buffer with configurable endurance
- **CRC-16** — portable software CRC protects every Flash element
- **Power-loss safe** — page-header state machine with recovery on next init
- **Dual-bank firmware** — bank-relative sector offsets; `E3oF_PrepareSwap` mirrors data before image switch
- **Multi-instance** — independent pools of EEPROM bytes
- **PC-testable** — full off-target testing with RAM-backed mock Flash

## API

```c
E3oF_Instance g_eeprom;
uint8_t shadow[312];
uint8_t dirty[E3OF_WRITTEN_FLAGS_SIZE(sizeof(shadow))];
const uint32_t sectors[] = { 0x0F0000UL, 0x0F2000UL };
E3oF_Config cfg = {
    sectors, 2U,
    shadow, sizeof(shadow),
    dirty
};

// Lifecycle
EE_Status E3oF_Init(E3oF_Instance* inst, const E3oF_Config* config, EE_Erase_type eraseType);
EE_Status E3oF_Format(E3oF_Instance* inst, EE_Erase_type eraseType);

// Read / Write (virtAddr is a zero-based byte index; size may span bytes)
EE_Status E3oF_Read(E3oF_Instance* inst, uint16_t virtAddr, uint8_t* data, uint16_t size);
EE_Status E3oF_Write(E3oF_Instance* inst, uint16_t virtAddr, const uint8_t* data, uint16_t size);

// Background sync
EE_Status E3oF_Sync(E3oF_Instance* inst);
uint16_t  E3oF_PendingWrites(E3oF_Instance* inst);

// Cleanup (page transfer + erase)
EE_Status E3oF_CleanUp(E3oF_Instance* inst);
EE_Status E3oF_CleanUp_IT(E3oF_Instance* inst);

// Firmware image switch
EE_Status E3oF_PrepareSwap(E3oF_Instance* inst);
bool      E3oF_WasSwapped(E3oF_Instance* inst);
```

## Configuration

Flash geometry limits are compile-time constants in `e3of_conf.h`; each instance's EEPROM size is `shadow_ram_size`, and the dirty-flag buffer must be `E3OF_WRITTEN_FLAGS_SIZE(shadow_ram_size)` bytes:

| Parameter | Description |
|---|---|
| `EEPROM_SECTOR_OFFSETS` | Bank-relative Flash sector offsets |
| `PAGES_NUMBER` | Number of EEPROM pages (≥ 2, any value) |
| `CYCLES_NUMBER` | Endurance multiplier (1 = 10K erase cycles/page) |
| `E3OF_YEARS_TARGET` | Design endurance target in years |

See `config/e3of_conf_test.h` and `config/e3of_conf_h5.h` for examples.

## Element Layout (128-bit Flash)

```
Bits [127:32]     Bits [31:16]     Bits [15:0]
┌────────────────┬────────────────┬──────────┐
│ Data (12 bytes)│ CRC-16         │ VirtAddr │
└────────────────┴────────────────┴──────────┘
```

One element = one Flash quad-word (16 bytes). User data is packed in 12-byte virtual EEPROM blocks; public byte index 0 maps to internal Flash ID 1. IDs 0 and 0xFFFF are invalid, and 0xFFFE is reserved for the swap marker. Each 8 KB page holds 508 elements.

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

void     FI_ResolveSectorAddresses(uint32_t inactive_bank_base,
                                   const uint32_t* sector_offsets,
                                   uint8_t page_count,
                                   uint32_t* addresses);
uint32_t FI_MirrorSectorAddress(uint32_t active_bank_base, uint32_t sector_offset);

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
├── test/                   # PC test suite (20 tests)
└── doc/                    # Doxygen config
```

## License & Attribution

Clean-room implementation. Design informed by AN4894 and X-CUBE-EEPROM v8.0.0, but contains zero code from that package — no includes, no linking, no shared source.
