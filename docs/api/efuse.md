# `idf_cpp::efuse` (`idf_cpp_efuse`) — Self-Contained Developer Reference

> **Status & Verification Tiers (`ADR-008`):**
> - **Current Phase 2 Status:** **`Contract-Verified [Mode B+]`** (public C++26 headers & Tier-A contracts syntax/IWYU/strip-verified across `esp32`, `esp32s2`, `esp32s3`; out-of-line `src/*.cpp` implementations land in Phase 6).
> - **Target Verification Tiers:** Classic `esp32` (`S0`: planned `HIL-verified [S0]` + `QEMU-verified`), `esp32s2` (`S1`: `Compile-verified [S1]`), `esp32s3` (`S1`: `Compile-verified [S1]` + planned `QEMU-verified`).

This guide is **100% self-contained**: it covers ESP-IDF eFuse hardware blocks, coding schemes (`None`, `3/4`, `Repeat`, `Reed-Solomon`), batch programming rules, one-time-programmable (OTP) field descriptors, key-slot provisioning/destruction, ROM security fuses, eFuse HAL accessors, and S2/S3 RTC ADC calibration readers. Individual method contracts live in [`include/idf_cpp/efuse/*.hpp`](../../components/idf_cpp_efuse/include/idf_cpp/efuse/efuse.hpp) and are linked rather than duplicated here.

---

## 1. Component Integration & Header Topology

```cmake
idf_component_register(
    SRCS "app_main.cpp"
    REQUIRES idf_cpp_efuse
)
```

`idf_cpp_efuse` requires `idf_cpp_core`, `efuse`, and `hal`. Notice that ESP-IDF's raw `esp_efuse_table.h` and `esp32s3/esp_efuse_rtc_calib.h` lack `#pragma once`/`#ifndef` include guards and leak macro aliases (`ARB-003`), so `idf_cpp::efuse` **isolates** them strictly inside Phase 6 `.cpp` translation units and exposes clean C++26 interfaces instead.

| Header | Primary Abstractions | Source C Headers Wrapped |
| :--- | :--- | :--- |
| [`efuse.hpp`](../../components/idf_cpp_efuse/include/idf_cpp/efuse/efuse.hpp) | Umbrella re-export + `BatchBurnGuard`, `read_reg()`, block/key/revoke/security APIs | `esp_efuse.h`, `esp_efuse_chip.h` |
| [`types.hpp`](../../components/idf_cpp_efuse/include/idf_cpp/efuse/types.hpp) | `kKeyBlockCount`, `Has*` concepts, `errc::*`, `BlockId`, `KeyBlock`, `CodingScheme`, `KeyPurpose`, `is_purpose_allowed_on_block()`, `RomLogScheme`, `DigestSlot` | `esp_efuse.h`, `esp_efuse_chip.h` (`esp32`, `s2`, `s3`) |
| [`field.hpp`](../../components/idf_cpp_efuse/include/idf_cpp/efuse/field.hpp) | `FieldDesc` (`from_c_table()`, `read_bit()`, `read_blob()`, `read_value<T>()`, `write_*()`) | `esp_efuse.h` |
| [`table.hpp`](../../components/idf_cpp_efuse/include/idf_cpp/efuse/table.hpp) | `idf_cpp::efuse::fields::*()` (`FieldDesc` getters isolating unguarded C tables) | `esp_efuse_table.h` (`esp32`, `s2`, `s3`) *(isolated)* |
| [`hal_and_calib.hpp`](../../components/idf_cpp_efuse/include/idf_cpp/efuse/hal_and_calib.hpp) | `idf_cpp::efuse::hal::*`, `AdcUnit`, `AdcAtten`, `s2_rtc_calib::*`, `s3_rtc_calib::*` | `hal/efuse_hal.h`, `esp_efuse_rtc_table.h`, `esp_efuse_rtc_calib.h` *(isolated)* |

---

## 2. Hardware Architecture, Bit Order & Coding Schemes

Each eFuse block holds **256 physical bits** (8 × 32-bit registers) mapped in **little-endian bit order** (bit 0 of register 0 is LSB of byte 0). Unburned physical eFuses can only transition `0 -> 1`, never `1 -> 0` (except during virtual mode testing with `CONFIG_EFUSE_VIRTUAL`).

### Block Layout (`S0` vs. `S1`)

| Block | `esp32` (`S0`) | `esp32s2` / `esp32s3` (`S1`) | Notes |
| :--- | :--- | :--- | :--- |
| **`Block0`** | System parameters (`None` coding) | System parameters (`None`, 4× HW backup) | Cannot be read/write protected as a whole block; `read_reg(Block0)` is rejected (`ARB-002`) |
| **`Block1`** | `Key0` (Flash Encryption / User) | `MAC_SPI_8M_SYS` (`RS` coding) | `S1`: system factory/SPI/ADC/chip-ver parameters |
| **`Block2`** | `Key1` (Secure Boot V2 / User) | `SYS_DATA_PART1` (`RS` coding) | `S1`: system/calib/unique ID parameters |
| **`Block3`** | `Key2` (User / Custom MAC) | `USER_DATA` (`RS` coding) | User data / Custom MAC |
| **`Block4..8`** | *Absent* | `Key0..Key4` (`RS` coding) | 256-bit programmable keys + `KeyPurpose` |
| **`Block9`** | *Absent* | `Key5` (`RS` coding) | **`esp32s3` errata (`kHasBlock9KeyPurposeQuirk`):** cannot hold XTS-AES Flash/PSRAM keys |
| **`Block10`** | *Absent* | `SYS_DATA_PART2` (`RS` coding) | System data part 2 |

### Coding Schemes & Batch Burn Constraints
- **`None` (`ESP32` `BLK0`, or `BLK1–3` if uncoded):** All 256 bits usable; individual bits/fields can be burned incrementally as long as `1 -> 0` is never attempted.
- **`ThreeFour` (`3/4`, `ESP32` `BLK1–3`):** Four 64-bit coding units per block (6 data bytes + 2 checksum bytes = **192 usable bits** / 6 registers). Each coding unit can be burned **only once**; writing multiple fields in one unit requires `BatchBurnGuard`.
- **`Repeat` (`ESP32` `BLK1–3`):** **128 usable bits** / 4 registers (not recommended for common tables).
- **`ReedSolomon` (`RS(44, 32)`, `ESP32-S2`/`S3` `BLK1–10`):** 256 data bits + 96-bit check symbols correcting up to 6 bytes. Because check symbols cover the entire block, **each `S1` data/key block can be burned only ONCE** — writing any extra bit later corrupts the RS check symbols! Stage all writes in a block together using **`BatchBurnGuard`**.

---

## 3. Non-Nestable `BatchBurnGuard` & Zero-`assert()` Safety ([`efuse.hpp`](../../components/idf_cpp_efuse/include/idf_cpp/efuse/efuse.hpp))

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Active: "BatchBurnGuard::begin()"
    Active --> Active: "FieldDesc::write_*() / write_reg() / set_*_protect()"
    Active --> Committed: "guard.commit() -> esp_efuse_batch_write_commit()"
    Active --> Cancelled: "guard.cancel() or ~BatchBurnGuard()"
    Committed --> [*]
    Cancelled --> [*]
    Active --> ErrorInvalidState: "Nested begin() rejected (ARB-006)"
```

### Mandatory `BatchBurnGuard` Contracts
1. **Strictly Non-Nestable (`ARB-006`):** Underlying `esp_efuse_api.c` leaks its recursive `_lock_t` whenever `esp_efuse_batch_write_begin()` is called recursively (every `begin()` takes the lock, but `cancel()`/`commit()` releases it only once on count `0`). `BatchBurnGuard::begin()` tracks batch ownership and returns **`Error::invalid_state()`** on nested re-entry.
2. **Same-Task Affinity:** `commit()`, `cancel()`, and `~BatchBurnGuard()` must run on the task that called `begin()`.
3. **Uncommitted Read Isolation:** Reads (`FieldDesc::read_*()`, `read_reg()`, `read_block()`) during an active batch always return previously **committed** values, never uncommitted staged writes.
4. **Prohibited Inside Batch:** Never call `write_key()`, `write_keys()`, or `destroy_key_block()` while a `BatchBurnGuard` is active (they manage batch burning internally).

### Eliminated `assert()` Traps (`ARB-002`, `ARB-006`, `ARB-008`)
- `FieldDesc::from_c_table()` checks `table != nullptr && table[0] != nullptr && bit_size > 0`, eliminating null-deref crashes in `esp_efuse_write_field_bit()`.
- `FieldDesc::read_bit()` validates `bit_size() == 1` and routes through `esp_efuse_read_field_blob()` (never `esp_efuse_read_field_bit()`).
- `read_reg(block, reg_idx)` rejects `Block0` and out-of-range coding-scheme registers (`ThreeFour` `>= 6`, `Repeat` `>= 4`, others `>= 8`) and delegates to `esp_efuse_read_block()` (never `esp_efuse_read_reg()` which `assert()`s on error).
- `get_key_dis_read()`, `set_key_dis_read()`, `get_key_dis_write()`, `set_key_dis_write()`, `is_digest_revoked()`, `s2_rtc_calib::*`, and `s3_rtc_calib::*` all bounds-check their strong enum inputs (`KeyBlock`, `DigestSlot`, `AdcUnit`, `AdcAtten`) before calling ESP-IDF C APIs.

---

## 4. Field Descriptors, HAL & S2/S3 Calibration ([`field.hpp`](../../components/idf_cpp_efuse/include/idf_cpp/efuse/field.hpp), [`table.hpp`](../../components/idf_cpp_efuse/include/idf_cpp/efuse/table.hpp), [`hal_and_calib.hpp`](../../components/idf_cpp_efuse/include/idf_cpp/efuse/hal_and_calib.hpp))

- **Built-In Fields (`idf_cpp::efuse::fields`):** Access common fields (`fields::mac()`, `fields::custom_mac()`, `fields::secure_version()`, `fields::wr_dis()`, `fields::rd_dis()`) and target-gated fields (`fields::dis_download_mode()`, `fields::uart_download_dis()`, `fields::user_data()`, etc.) without ever including `esp_efuse_table.h`.
- **Custom Fields:** Generate your custom CSV via `idf.py efuse-custom-table`, include your private custom table header once in an application `.cpp`, and wrap symbols via `FieldDesc::from_c_table(ESP_EFUSE_MY_FIELD)`.
- **Raw HAL (`idf_cpp::efuse::hal`):** Functions in `hal` (`get_factory_mac()`, `chip_revision()`, `block_version()`, `is_flash_encryption_enabled()`) read hardware eFuse registers directly and are **IRAM-safe**. Note: `hal::get_factory_mac()` uses an `alignas(4)` staging buffer to satisfy `efuse_hal_get_mac()` alignment (`ARB-011`). By contrast, `idf_cpp::efuse::is_flash_encryption_enabled()` (non-HAL) is **not IRAM-safe** when `CONFIG_EFUSE_VIRTUAL_KEEP_IN_FLASH` is enabled.
- **S2/S3 RTC Calibration (`s2_rtc_calib` / `s3_rtc_calib`):** Target-gated namespaces wrap ADC Vref/init-code/voltage calibration parameters with zero `assert()` or out-of-bounds table indexing traps.

---

## 5. Multi-SoC (`S0` vs. `S1`) Capability Matrix

| Capability / Property | `esp32` (`S0`) | `esp32s2` (`S1`) | `esp32s3` (`S1`) | C++26 Trait / Symbol |
| :--- | :---: | :---: | :---: | :--- |
| **Phase 2 Verification Status** | `Contract-Verified [Mode B+]` | `Contract-Verified [Mode B+]` | `Contract-Verified [Mode B+]` | Target: `HIL-verified [S0]` / `Compile-verified [S1]` |
| **Blocks (`BlockId`)** | `Block0..Block3` (`4`) | `Block0..Block10` (`11`) | `Block0..Block10` (`11`) | `BlockId` |
| **Key Blocks (`KeyBlock`)** | `Key0..Key2` (`3`) | `Key0..Key5` (`6`) | `Key0..Key5` (`6`) | `kKeyBlockCount` |
| **Coding Schemes** | `None`, `ThreeFour`, `Repeat` | `None` (`BLK0`), `ReedSolomon` (`BLK1–10`) | `None` (`BLK0`), `ReedSolomon` (`BLK1–10`) | `CodingScheme`, `coding_scheme()` |
| **Programmable Key Purpose** | Fixed (`S0`); `get_keypurpose_dis_write() == true` | Programmable (`purpose_field`, `set_key_purpose`) | Programmable (`purpose_field`, `set_key_purpose`) | `kHasKeyPurposeField`, `HasKeyPurposeField<>` |
| **`BLK9` (`Key5`) XTS-AES Quirk** | N/A | None | **Cannot hold XTS-AES keys** | `kHasBlock9KeyPurposeQuirk`, `is_purpose_allowed_on_block()` |
| **Secure Boot Key Revocation** | **Absent** (`Rev>=3.0` digests only) | 3 slots (`Slot0..2`) | 3 slots (`Slot0..2`) | `kHasSecureBootRevokeKey`, `HasSecureBootRevokeKey<>` |
| **Secure Boot Digests** | Only if `CONFIG_ESP32_REV_MIN_FULL >= 300` | `3` (`Slot0..2`) | `3` (`Slot0..2`) | `kHasSecureBootKeyDigests`, `kSecureBootKeyDigestCount` |
| **ROM Secure Download Mode** | **Absent** (`disable_rom_download_mode` rev>=3) | Supported | Supported | `kHasSecureDlMode`, `enable_rom_secure_download_mode()` |
| **Disable Basic ROM Console** | `disable_basic_rom_console()` | N/A | N/A | `#if CONFIG_IDF_TARGET_ESP32` |
| **RTC ADC Calib Namespace** | Legacy ADC eFuse fields | `s2_rtc_calib` | `s3_rtc_calib` | `s2_rtc_calib` / `s3_rtc_calib` |

---

## 6. Complete `sdkconfig` (`CONFIG_*`) Reference

| Option | Default / Notes | Effect on `idf_cpp::efuse` |
| :--- | :--- | :--- |
| `CONFIG_EFUSE_CUSTOM_TABLE` / `CONFIG_EFUSE_CUSTOM_TABLE_FILENAME` | `n` / `"main/esp_efuse_custom_table.csv"` | Compiles user-defined eFuse table symbols wrapped via `FieldDesc::from_c_table()` |
| `CONFIG_EFUSE_VIRTUAL` | `n` (target) / `y` (Linux) | Virtualizes eFuse reads/writes in RAM without burning physical OTP fuses |
| `CONFIG_EFUSE_VIRTUAL_KEEP_IN_FLASH` | `n` (`depends on EFUSE_VIRTUAL`) | Persists virtual eFuses in an `efuse` data partition (`0x2000`); enables `init_virtual_mode_in_flash()` |
| `CONFIG_EFUSE_VIRTUAL_LOG_ALL_WRITES` | `n` | Logs simulated virtual eFuse writes |
| `CONFIG_EFUSE_CODE_SCHEME_SELECTOR` | `3_4` (`esp32` only) | Selects coding scheme compatibility (`NONE`, `3_4`, `REPEAT`) for `esp32` CSV table checks |
| `CONFIG_EFUSE_MAX_BLK_LEN` | `192` (`esp32` 3/4) / `256` (`S1`) | Maximum field bit count enforced by table generator |
| `CONFIG_ESP32_REV_MIN_FULL` | `0` (`esp32` only) | `>= 300` enables `read_secure_boot_key_digests()` (`kHasSecureBootKeyDigests`) |

---

## 7. Idiomatic C++26 Recipes

```cpp
#include "idf_cpp/core/core.hpp"
#include "idf_cpp/efuse/efuse.hpp"

idf_cpp::Status inspect_and_read_mac() noexcept {
    const idf_cpp::MacAddress factory_mac = idf_cpp::efuse::hal::get_factory_mac();
    const auto mac_str = factory_mac.to_fixed_string();
    idf_cpp::log::info("EFUSE", "Factory MAC=%s rev=%lu flash_enc=%d",
                   mac_str.c_str(),
                   static_cast<unsigned long>(idf_cpp::efuse::hal::chip_revision()),
                   idf_cpp::efuse::hal::is_flash_encryption_enabled() ? 1 : 0);

    auto ver = idf_cpp::efuse::fields::secure_version().read_value<uint32_t>();
    if (!ver.has_value()) {
        return std::unexpected(ver.error());
    }
    idf_cpp::log::info("EFUSE", "Secure version=%lu", static_cast<unsigned long>(*ver));

    if constexpr (idf_cpp::efuse::kHasKeyPurposeField) {
        const std::size_t free_keys = idf_cpp::efuse::count_unused_key_blocks();
        idf_cpp::log::info("EFUSE", "Unused key slots=%u", static_cast<unsigned>(free_keys));
    }
    return {};
}
```
