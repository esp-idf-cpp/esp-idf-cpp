# `C01_rem` Mode B+ Chunk Design Report (`idf_cpp_sys`, `idf_cpp_efuse`, `idf_cpp_console`)

> **Chunk:** `C01_rem` (Remainder of `C01` excluding `idf_cpp_core`) — Wave `2A` (Tier 1)
> **Binding Spec:** [`docs/phase2/audits/C01_rem_audit_or_arbiter.md`](audits/C01_rem_audit_or_arbiter.md) (`ARB-001`–`ARB-013`)
> **Input Surface:** [`docs/phase2/inputs/C01_rem_leg2_surface.json`](inputs/C01_rem_leg2_surface.json)
> **Verification Status:** `Contract-Verified [Mode B+]` (`S0` `esp32` + `S1` `esp32s2`/`esp32s3` public `.hpp` contracts & Tier-B self-contained guides; Phase 6 `.cpp` implementations deferred until after Phase 4 seam lock & Phase 5 audit)

---

## 1. Header & Symbol Coverage Table (`51 / 51` Manifest Headers Accounted)

### 1.1 Accounting Summary

| Bucket | Component / Domain | Header Count | LOC | Status |
| :--- | :--- | :---: | :---: | :--- |
| Active S1 (`sys`) | `components/idf_cpp_sys/` (`idf_cpp::sys`) | `14` | `2,479` | Covered (`7` public `.hpp` headers) |
| Active S1 (`efuse`) | `components/idf_cpp_efuse/` (`idf_cpp::efuse`) | `10` | `2,116` | Covered (`5` public `.hpp` headers) |
| Active S1 (`console`) | `components/idf_cpp_console/` (`idf_cpp::console`) | `1` | `466` | Covered (`3` public `.hpp` headers) |
| **Active S1 Subtotal** | **`C01_rem`** | **`25`** | **`5,061`** | **`25 / 25` (`0` orphans, `0` S2–S4 leaks)** |
| Core-Excluded (`already_in_core`) | `components/idf_cpp_core/` (`idf_cpp::core`) | `26` | `4,449` | Covered in Phase 1 (unchanged; see `ARB-013`) |
| Layer C | — | `0` | `0` | N/A |
| **Grand Total (`C01`)** | — | **`51`** | **`9,510`** | **`51 / 51` Accounted** |

### 1.2 Active S1 Header Coverage (`25 / 25`)

| Raw ESP-IDF Header Path (Verbatim) | LOC | SoC Tier | Target Domain / Header | Coverage Class | Key C++26 Mapping & Arbitration Notes |
| :--- | :---: | :---: | :--- | :--- | :--- |
| `components/console/esp_console.h` | 466 | `S0+S1` | `idf_cpp::console` (`types.hpp`, `command.hpp`, `console.hpp`) | `Wrapped` | `ConsoleSession`, `Command`, `ScopedCommand`, typestate `Repl<StateTag>`, `ReplConfig`, `ConsoleConfig`, `UartDevConfig`, `HelpVerboseLevel`; excludes `MAX_NUM` & empty USB structs (`ARB-005`, `ARB-009`, `ARB-012`) |
| `components/efuse/esp32/include/esp_efuse_chip.h` | 59 | `S0` | `idf_cpp::efuse` (`types.hpp`) | `SoC-Conditional` | `BlockId` (`Block0..Block3`), `KeyBlock` (`Key0..Key2`), `CodingScheme`, fixed S0 `KeyPurpose` |
| `components/efuse/esp32/include/esp_efuse_table.h` | 173 | `S0` | `idf_cpp::efuse` (`table.hpp`) | `SoC-Conditional` | Isolated out-of-line in `idf_cpp::efuse::fields::*()` (`ARB-003`: NEVER included in `.hpp`) |
| `components/efuse/esp32s2/include/esp_efuse_chip.h` | 81 | `S1` | `idf_cpp::efuse` (`types.hpp`) | `SoC-Conditional` | `BlockId` (`Block0..Block10`), `KeyBlock` (`Key0..Key5`), `CodingScheme::ReedSolomon`, S1 programmable `KeyPurpose` |
| `components/efuse/esp32s2/include/esp_efuse_rtc_table.h` | 105 | `S1` | `idf_cpp::efuse` (`hal_and_calib.hpp`) | `SoC-Conditional` | `idf_cpp::efuse::s2_rtc_calib` with bounds-checked `AdcUnit`/`AdcAtten` & tag `1..33` (`ARB-008`) |
| `components/efuse/esp32s2/include/esp_efuse_table.h` | 262 | `S1` | `idf_cpp::efuse` (`table.hpp`) | `SoC-Conditional` | Isolated out-of-line in `idf_cpp::efuse::fields::*()` (`ARB-003`: NEVER included in `.hpp`) |
| `components/efuse/esp32s3/include/esp_efuse_chip.h` | 81 | `S1` | `idf_cpp::efuse` (`types.hpp`) | `SoC-Conditional` | S1 blocks/purposes + `kHasBlock9KeyPurposeQuirk` (`BLK9`/`Key5` XTS-AES restriction) |
| `components/efuse/esp32s3/include/esp_efuse_rtc_calib.h` | 52 | `S1` | `idf_cpp::efuse` (`hal_and_calib.hpp`) | `SoC-Conditional` | Isolated out-of-line in `idf_cpp::efuse::s3_rtc_calib` (`ARB-003`: unguarded header NEVER included in `.hpp`; `ARB-008` zero `assert()`) |
| `components/efuse/esp32s3/include/esp_efuse_table.h` | 306 | `S1` | `idf_cpp::efuse` (`table.hpp`) | `SoC-Conditional` | Isolated out-of-line in `idf_cpp::efuse::fields::*()` (`ARB-003`: NEVER included in `.hpp`) |
| `components/efuse/include/esp_efuse.h` | 886 | `S0+S1` | `idf_cpp::efuse` (`types.hpp`, `field.hpp`, `efuse.hpp`) | `Wrapped` | `FieldDesc`, non-nestable `BatchBurnGuard` (`ARB-006`), `read_reg` via `read_block` (`ARB-002`), block/key/revoke/security ops; `SOC_RECOVERY_BOOTLOADER_SUPPORTED` / `SOC_ECDSA_*` deferred (`S2–S4`) |
| `components/esp_app_format/include/esp_app_desc.h` | 84 | `S0+S1` | `idf_cpp::sys` (`image_desc.hpp`) | `Wrapped` | `AppDescView` (`current`, `from_struct`, `parse_bytes`, bounded `strnlen`, DRAM `elf_sha256_str()`, `copy_elf_sha256_hex` `ARB-012`) |
| `components/esp_bootloader_format/include/esp_bootloader_desc.h` | 49 | `S0+S1` | `idf_cpp::sys` (`image_desc.hpp`) | `Wrapped` | `BootloaderDescView` (`current_compiled` with weak-symbol warning, `from_struct`, `parse_bytes` `ARB-012`) |
| `components/esp_stdio/include/esp_stdio.h` | 50 | `S0+S1` | `idf_cpp::sys` (`stdio.hpp`) | `Wrapped` | `kConsoleVfsPath`, `register_stdio()`, `StdioDriverGuard` (`ARB-009`) |
| `components/esp_stdio/include/esp_stdio_cli_config.h` | 49 | `S0+S1` | `idf_cpp::sys` (`stdio.hpp`) & `idf_cpp::console` (`types.hpp`) | `Thin-Adapter` | `UartDevConfig::defaults()` in `console/types.hpp` (`ARB-009`); omits empty USB macro structs |
| `components/esp_stdio/include/esp_system_console.h` | 21 | `S0+S1` | `idf_cpp::sys` (`stdio.hpp`) | `Wrapped` | `put_console_char(char)` |
| `components/esp_system/include/esp_debug_helpers.h` | 152 | `S0+S1` | `idf_cpp::sys` (`debug.hpp`) | `Wrapped` / `Deprecated-Skip` | `BacktraceFrame`, `IDF_CPP_FORCE_INLINE` `capture_backtrace_start()`, `next_backtrace_frame()`, `print_*`; `esp_set_breakpoint_if_jtag` (`ARB-001`) & deprecated watchpoints (`C04` `esp_cpu.h`) skipped |
| `components/esp_system/include/esp_system.h` | 125 | `S0+S1` | `idf_cpp::sys` (`system.hpp`) | `Wrapped` | `ResetReason`, `ShutdownHandlerGuard`, `restart()`, `system_abort()`, heap observers (`free_heap_size()`, `free_internal_heap_size()`, `minimum_free_heap_size()`) |
| `components/esp_system/include/esp_task.h` | 60 | `S0+S1` | `idf_cpp::sys` (`system.hpp`) | `SoC-Conditional` | `idf_cpp::sys::task_defaults` with `#if defined(CONFIG_...)` guards for `MINIMAL_BUILD ON` (`ARB-007`) |
| `components/esp_system/include/esp_task_wdt.h` | 209 | `S0+S1` | `idf_cpp::sys` (`task_wdt.hpp`) | `Wrapped` | `kHasTaskWdt`, `kAllCoresMask`, `kCoreMask<...>`, `TaskWdtSubscription`, `TaskWdtUser`, `TaskWdt` (`ARB-004`) |
| `components/esp_system/include/libunwind.h` | 136 | `S0+S1` | `idf_cpp::sys` (`debug.hpp`) | `SoC-Conditional` (`Xtensa-Skip`) | `kHasLibunwind = false`, `HasLibunwind<>` concept; header NEVER included on Xtensa (`ARB-010`) |
| `components/esp_usb_cdc_rom_console/include/esp_vfs_cdcacm.h` | 68 | `S1` | `idf_cpp::sys` (`stdio.hpp`) | `SoC-Conditional` | `kHasCdcAcmVfs`, `LineEnding`, `CdcAcmVfs` gated on `CONFIG_VFS_SUPPORT_IO && CONFIG_ESP_CONSOLE_USB_CDC`; isolated out-of-line (`ARB-009`) |
| `components/hal/include/hal/efuse_hal.h` | 111 | `S0+S1` | `idf_cpp::efuse` (`hal_and_calib.hpp`) | `Wrapped` | `idf_cpp::efuse::hal::*` (`get_factory_mac()` 4B-aligned `ARB-011`, chip/block rev, flash encryption); recovery bootloader deferred (`S2–S4`) |
| `components/soc/esp32/include/soc/clk_tree_defs.h` | 496 | `S0` | `idf_cpp::sys` (`clk_tree_defs.hpp`) | `Wrapped` | Normalized clock enums, `idf_cpp::Hz` approx freqs, `ModuleClock::to_soc()`, `ClockCalSource` |
| `components/soc/esp32s2/include/soc/clk_tree_defs.h` | 466 | `S1` | `idf_cpp::sys` (`clk_tree_defs.hpp`) | `Wrapped` | Includes `LedcClockSource` (confirmed present `L422–439` per `ARB-008`), `Systimer`/`TempSensor`/`GlitchFilter` |
| `components/soc/esp32s3/include/soc/clk_tree_defs.h` | 514 | `S1` | `idf_cpp::sys` (`clk_tree_defs.hpp`) | `Wrapped` | Includes `PllF80M`, `CamClockSource`, `LedcClockSource`, `I2sClockSource::External`, `Systimer` |

### 1.3 Core-Excluded Headers Accounting (`26 / 26` — `idf_cpp_core`)

All 26 `already_in_core` headers (`4,449` LOC) remain owned by Phase 1 `components/idf_cpp_core/` (Gate 7 untouched):
- **`esp_common` (10 headers, 1,083 LOC):** `components/esp_common/include/{esp_assert.h, esp_attr.h, esp_bit_defs.h, esp_check.h, esp_compiler.h, esp_err.h, esp_fault.h, esp_idf_version.h, esp_macros.h, esp_types.h}`
- **`esp_rom` (1 header, 169 LOC):** `components/esp_rom/include/esp_rom_sys.h`
- **`log` (11 headers, 1,521 LOC):** `components/log/include/{esp_log.h, esp_log_args.h, esp_log_attr.h, esp_log_buffer.h, esp_log_color.h, esp_log_config.h, esp_log_format.h, esp_log_level.h, esp_log_timestamp.h, esp_log_write.h, inttypes_ext.h}`
- **`soc` (4 headers, 1,415 LOC):** `components/soc/esp32/include/soc/soc_caps.h`, `components/soc/esp32s2/include/soc/soc_caps.h`, `components/soc/esp32s3/include/soc/soc_caps.h`, `components/soc/include/soc/soc_caps_eval.h`

> **`ARB-013` Core Follow-Up Item:** `components/esp_common/include/esp_fault.h` (`ESP_FAULT_ASSERT`) and non-log APIs in `components/esp_rom/include/esp_rom_sys.h` (`esp_rom_delay_us`, `esp_rom_get_reset_reason`, `esp_rom_route_intr_matrix`, `esp_rom_get_cpu_ticks_per_us`, `esp_rom_set_cpu_ticks_per_us`) sit in `already_in_core` without `idf_cpp_core` wrappers. Per Gate 7 (`idf_cpp_core` frozen in Phase 2), these are logged for Phase 4 `/swarm` triage and follow-up assignment (`idf_cpp::core` or `idf_cpp::sys`/`idf_cpp::pm`).

---

## 2. Domain Resource & Ownership Graph

```mermaid
flowchart TD
    subgraph SYS["idf_cpp_sys (idf_cpp::sys)"]
        SH["ShutdownHandlerGuard\n(Move-only RAII, max 5 LIFO hooks)"]
        WDT_SUB["TaskWdtSubscription\n(Move-only RAII TaskHandle_t)"]
        WDT_USR["TaskWdtUser\n(UniqueHandle<TaskWdtUserTraits> + DRAM FixedString)"]
        STDIO["StdioDriverGuard\n(Move-only RAII VFS IO driver)"]
        DESC["AppDescView / BootloaderDescView\n(Non-owning DROM/copy views)"]
    end

    subgraph EFUSE["idf_cpp_efuse (idf_cpp::efuse)"]
        BATCH["BatchBurnGuard\n(Move-only, strictly non-nestable batch lock)"]
        FLD["FieldDesc\n(Non-null descriptor wrapper)"]
        HAL["hal::* + s2_rtc_calib / s3_rtc_calib\n(Stateless HW register / RTC calib)"]
        BATCH -->|"stages writes (uncommitted reads hidden)"| FLD
    end

    subgraph CON["idf_cpp_console (idf_cpp::console)"]
        SESS["ConsoleSession\n(Move-only global singleton)"]
        SCMD["ScopedCommand\n(Move-only RAII deregister)"]
        CMD["Command\n(Mutually exclusive stateless / ctx)"]
        REPL_I["Repl<ReplInitializedState>\n(TypestateHandle)"]
        REPL_R["Repl<ReplRunningState>\n(TypestateHandle)"]
        SESS ---|"mutually exclusive"| REPL_I
        SESS -->|"register_scoped_command()"| SCMD
        CMD --> SESS
        REPL_I -->|"std::move(r).start()"| REPL_R
        REPL_R -->|"std::move(r).stop() [kHasStoppableRepl]"| STOP["Cleaned up via esp_console_stop_repl()"]
    end
```

---

## 3. Syntax-Verified C++26 `.hpp` Contracts & Usage Snippets

All `15` public headers across `idf_cpp_sys`, `idf_cpp_efuse`, and `idf_cpp_console` use header-only `INTERFACE` registration in Phase 2, placing non-inline methods and `Traits::destroy()` out-of-line for clean `strip_hpp_bodies.py` extraction (`Gate 6`).

### Usage Snippets (Zero `.value()`, Zero `<iostream>`/`<format>`)

1. **System & TWDT (`idf_cpp/sys/sys.hpp`):**
   ```cpp
   auto twdt_user = idf_cpp::sys::TaskWdtUser::create<"telemetry">();
   if (twdt_user.has_value()) {
       (void)twdt_user->feed();
   }
   ```
2. **eFuse Batch & Fields (`idf_cpp/efuse/efuse.hpp`):**
   ```cpp
   auto batch = idf_cpp::efuse::BatchBurnGuard::begin();
   if (batch.has_value()) {
       if (auto st = idf_cpp::efuse::fields::secure_version().write_cnt(1U); st.has_value()) {
           (void)batch->commit();
       }
   }
   ```
3. **Typestate REPL (`idf_cpp/console/console.hpp`):**
   ```cpp
   auto init = idf_cpp::console::Repl<>::create_stdio({.prompt = idf_cpp::zstring_view{"app> "}});
   if (init.has_value()) {
       auto running = std::move(*init).start();
       if (running.has_value() && idf_cpp::console::kHasStoppableRepl) {
           (void)std::move(*running).stop();
       }
   }
   ```

---

## 4. Embedded Safety & Footgun Register (`ARB-001`–`ARB-012`)

| ID | Hazard / Trap in Raw ESP-IDF v6.1 | Mitigation Enforced in `C01_rem` Contracts |
| :--- | :--- | :--- |
| **`ARB-001`** | `esp_set_breakpoint_if_jtag` declared in `esp_debug_helpers.h:44` with zero definition in v6.1 | Marked `Deprecated-Skip`; omitted from `idf_cpp/sys/debug.hpp` (prevents Phase 6 link failure). |
| **`ARB-002`** | `esp_efuse_read_reg()` calls `esp_efuse_read_block()` then `assert(err == ESP_OK)`, aborting on `BLK0` or `3/4` (`>=6`) / `Repeat` (`>=4`) OOB indices | `idf_cpp::efuse::read_reg()` rejects `Block0` & bounds-checks coding scheme, delegating directly to `esp_efuse_read_block()` -> `Result<uint32_t>`. |
| **`ARB-003`** | `esp_efuse_table.h` (S0/S1) and `esp32s3/esp_efuse_rtc_calib.h` have NO include guards and leak macro aliases | Completely excluded from public `.hpp`s; wrapped out-of-line via `idf_cpp::efuse::fields::*()` and `s3_rtc_calib::*()` in Phase 6 `.cpp`. |
| **`ARB-004`** | `esp_task_wdt_print_triggered_tasks` derefs null `p_twdt_obj`; `add_user` stores uncopied `user_name` ptr; `task_wdt.c` depends on `CONFIG_ESP_TASK_WDT_EN` | `print_triggered_tasks*` guards `esp_task_wdt_status(nullptr) == ESP_ERR_INVALID_STATE`; `TaskWdtUser::create<FixedString>()` stores internal-linkage DRAM `FixedString`; `kHasTaskWdt` trait exposed. |
| **`ARB-005`** | `esp_console_stop_repl` requires `CONFIG_VFS_SUPPORT_SELECT`; direct `repl->del()` causes task UAF; unstarted `Repl` leaks blocked task; re-registering `func`<->`func_w_context` triggers dual dispatch; zero `max_cmdline_*` crashes `esp_console_init` | `kHasStoppableRepl` gates clean stop; Tier-A warns against abandoning unstarted `Repl<ReplInitializedState>`; `register_command` dispatches uniformly via `func_w_context`; `ConsoleSession::create()` enforces `max_cmdline_length > 0 && max_cmdline_args > 0`. |
| **`ARB-006`** | Nested `esp_efuse_batch_write_begin` leaks recursive `_lock_t` (deadlocking other tasks); `write_field_bit` derefs `field[0]` unchecked | `BatchBurnGuard` prohibits nesting (`Error::invalid_state()`); `FieldDesc::from_c_table()` validates `table && table[0] && bit_size > 0`. |
| **`ARB-007`** | `esp_task.h` `ESP_TASK_TIMER_*`/`EVENT_*`/`TCPIP_*` expand `CONFIG_*` undefined under `MINIMAL_BUILD ON` | All subsystem-specific `idf_cpp::sys::task_defaults` constants are `#if defined(CONFIG_...)`-guarded. |
| **`ARB-008`** | `esp_efuse_rtc_table.c` & `esp_efuse_rtc_calib.c` assert/OOB-index on invalid `adc_unit`/`atten`/`tag`; `esp32` declares `systimer` enum despite `!SOC_SYSTIMER_SUPPORTED` | `s2_rtc_calib` / `s3_rtc_calib` validate `AdcUnit`/`AdcAtten`/`tag`; `SystimerClockSource` gated on `SOC_SYSTIMER_SUPPORTED`; `LedcClockSource` active on all 3 targets. |
| **`ARB-009`** | Empty `esp_console_dev_usb_{cdc,serial_jtag}_config_t` structs have `sizeof 0` (C) vs `1` (C++); `vfs_cdcacm.c` gated on `VFS_SUPPORT_IO && USB_CDC` | `idf_cpp_console` stays independent of `idf_cpp_sys`; `stdio.hpp` omits `esp_vfs_cdcacm.h` / `esp_vfs_common.h`; `Repl::create_usb_*` omit empty-struct args. |
| **`ARB-010`** | `libunwind.h` defines `UNW_UNKNOWN_TARGET == 1` and GNU `({...})` `unw_getcontext` on Xtensa | Excluded on Xtensa (`kHasLibunwind = false`, `HasLibunwind<>` concept). |
| **`ARB-011`** | `efuse_hal_get_mac` writes `uint32_t`+`uint16_t` requiring 4B alignment; `esp_chip_info.h`/`esp_mac.h` belong to `C04` | `hal::get_factory_mac()` uses `alignas(4) uint8_t buf[8]{}` staging; `esp_chip_info.h`/`esp_mac.h` remain strictly in `C04`. |
| **`ARB-012`** | Unaligned `reinterpret_cast` on raw `esp_*_desc_t` bytes; `esp_app_get_elf_sha256` returns `0` if `size < 2`; `argtable` retained for `help` | `parse_bytes()` uses `memcpy`; `copy_elf_sha256_hex()` rejects `size < 2`; `Command` accepts `void* argtable` with persistent lifetime contract. |

---

## 5. Cross-Chunk Seams & Core Primitive Requests (Phase 4 `/swarm` Inputs)

1. **`C01_rem (sys/image_desc)` ↔ `C09 (app_update)`:** `BootloaderDescView::current_compiled()` only reflects app compile-time config; `C09` (`esp_ota_get_bootloader_description` / `esp_ota_get_partition_description`) should return/accept `esp_bootloader_desc_t` / `esp_app_desc_t` compatible with `AppDescView::from_struct()` and `BootloaderDescView::from_struct()`.
2. **`C01_rem (sys/clk_tree_defs)` ↔ `C04 (idf_cpp_pm)` & `C05–C08` Drivers:** `idf_cpp::sys::ModuleClock`, `RootClock`, `ClockCalSource`, and peripheral `*ClockSource` enums form the shared clock vocabulary across `C04` (`esp_clk_tree.h`) and peripheral drivers.
3. **`C01_rem (sys/task_wdt & sys/debug)` ↔ `C02A (freertos)` & `C04 (esp_cpu.h)`:** `TaskWdtSubscription` accepts `TaskHandle_t` (`C02A` task handle seam); `debug.hpp` defers breakpoint/watchpoint APIs to `C04` (`esp_cpu.h`).
4. **`C01_rem (efuse/hal)` ↔ `C04 (esp_mac / esp_chip_info)` & `C05 (esp_adc)` & `C10 (Security)`:** `hal::get_factory_mac()` returns `idf_cpp::MacAddress`; `s2_rtc_calib` / `s3_rtc_calib` feed `C05` ADC calibration; `KeyBlock`/`KeyPurpose` coordinate with `C10` HMAC/DS/Flash-Encryption/Secure-Boot wrappers.
5. **`C01_rem (sys/stdio & console)` ↔ `C06 (UART / USB-Serial-JTAG)` & `C09 (VFS)`:** `LineEnding`, `UartDevConfig` (`Baud`, `GpioPin`), and `kHasStoppableRepl` (`CONFIG_VFS_SUPPORT_SELECT`) align with `C06` and `C09`.
6. **Core Follow-Up (`ARB-013`):** Assign Phase 4 disposition for `esp_fault.h` (`ESP_FAULT_ASSERT`) and `esp_rom_sys.h` non-log APIs (`esp_rom_delay_us`, `esp_rom_get_reset_reason`, `esp_rom_route_intr_matrix`, `esp_rom_{get,set}_cpu_ticks_per_us`).

---

## 6. Multi-SoC (`S0` vs. `S1`) Delta & Verification-Tier Notes

- **Target Verification Scope (`ADR-008`):**
  - `esp32` (`S0`): `Contract-Verified [Mode B+]` in Phase 2 (target `HIL-verified [S0]` + `QEMU-verified` in Phase 6).
  - `esp32s2` (`S1`): `Contract-Verified [Mode B+]` in Phase 2 (target `Compile-verified [S1]` only — unsupported in QEMU).
  - `esp32s3` (`S1`): `Contract-Verified [Mode B+]` in Phase 2 (target `Compile-verified [S1]` + `QEMU-verified` in Phase 6).
- **Primary S0 vs. S1 Architectural Deltas:**
  1. **eFuse Geometry & Coding:** `S0` has `4` blocks (`Block0..Block3`, `Key0..Key2`) with fixed key purposes and `None`/`3/4`/`Repeat` coding schemes; `S1` has `11` blocks (`Block0..Block10`, `Key0..Key5`) with programmable `KeyPurpose`, `ReedSolomon` coding on `BLK1–10`, `DigestSlot` revocation, `enable_rom_secure_download_mode()`, and `esp32s3` `BLK9`/`Key5` XTS-AES errata (`kHasBlock9KeyPurposeQuirk`).
  2. **Clock Tree (`clk_tree_defs`):** `S0` (`8.5M/150k` RC, `24/26/40M` XTAL, `APLL`, `PllD2`, `RefTick`, no `Systimer`/`TempSensor`); `S2` (`8.5M/90k` RC, `40M` XTAL, `APLL`, `RefTick`, `TempSensor`, `Systimer`, `GlitchFilter`, `LEDC` with `XTAL`, no `PllD2`/`PllF80M`); `S3` (`17.5M/136k` RC, `32/40M` XTAL, `PllF80M`, `PllD2`, `Cam`, `Systimer`, `TempSensor`, `I2s::External`, no `APLL`/`RefTick`/`DAC`).
  3. **Console / Stdio Transports:** `S0` supports UART only; `S2` adds USB-OTG ROM CDC-ACM (`CdcAcmVfs`, `Repl::create_usb_cdc`); `S3` supports UART, USB-OTG ROM CDC-ACM, and USB-Serial-JTAG (`Repl::create_usb_serial_jtag`).
