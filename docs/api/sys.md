# `idf_cpp::sys` (`idf_cpp_sys`) — Self-Contained Developer Reference

> **Status & Verification Tiers (`ADR-008`):**
> - **Current Phase 2 Status:** **`Contract-Verified [Mode B+]`** (public C++26 headers & Tier-A contracts syntax/IWYU/strip-verified across `esp32`, `esp32s2`, `esp32s3`; out-of-line `src/*.cpp` implementations land in Phase 6).
> - **Target Verification Tiers:** Classic `esp32` (`S0`: planned `HIL-verified [S0]` + `QEMU-verified`), `esp32s2` (`S1`: `Compile-verified [S1]`), `esp32s3` (`S1`: `Compile-verified [S1]` + planned `QEMU-verified`).

This guide is **100% self-contained**: it covers ESP-IDF system lifecycle APIs, reset reasons, shutdown hooks, Task Watchdog Timer (TWDT) architecture, application/bootloader image descriptors, stdio/CDC-ACM VFS console setup, Xtensa stack backtracing, and SoC clock tree definitions so firmware projects never need to consult Espressif's `.rst` docs for `idf_cpp::sys`. Symbol-level preconditions live in [`include/idf_cpp/sys/*.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/sys.hpp) and are linked rather than duplicated here.

---

## 1. Component Integration & Header Topology

Require `idf_cpp_sys` in your component `CMakeLists.txt`:

```cmake
idf_component_register(
    SRCS "app_main.cpp"
    REQUIRES idf_cpp_sys
)
```

`idf_cpp_sys` depends on `idf_cpp_core`, `esp_system`, `esp_app_format`, `esp_bootloader_format`, `esp_stdio`, and conditionally `esp_usb_cdc_rom_console` + `vfs` when `CONFIG_SOC_USB_OTG_CONSOLE_SUPPORTED && CONFIG_ESP_CONSOLE_USB_CDC`.

| Header | Primary Abstractions | Source C Headers Wrapped |
| :--- | :--- | :--- |
| [`sys.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/sys.hpp) | Umbrella re-export (`// IWYU pragma: export`) | All `idf_cpp::sys` leaf headers |
| [`system.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/system.hpp) | `ResetReason`, `ShutdownHandlerGuard`, `restart()`, `system_abort()`, heap observers, `task_defaults::*` | `esp_system.h`, `esp_task.h` |
| [`task_wdt.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/task_wdt.hpp) | `kHasTaskWdt`, `kCoreMask<...>`, `TaskWdtConfig`, `TaskWdtSubscription`, `TaskWdtUser`, `TaskWdt` | `esp_task_wdt.h` |
| [`image_desc.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/image_desc.hpp) | `AppDescView`, `BootloaderDescView`, `parse_bytes()`, `elf_sha256_str()` | `esp_app_desc.h`, `esp_bootloader_desc.h` |
| [`stdio.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/stdio.hpp) | `LineEnding`, `StdioDriverGuard`, `register_stdio()`, `put_console_char()`, `CdcAcmVfs` | `esp_stdio.h`, `esp_stdio_cli_config.h`, `esp_system_console.h`, `esp_vfs_cdcacm.h` *(isolated)* |
| [`debug.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/debug.hpp) | `BacktraceFrame`, `capture_backtrace_start()`, `print_backtrace()`, `kHasLibunwind` | `esp_debug_helpers.h`, `libunwind.h` *(Xtensa-gated)* |
| [`clk_tree_defs.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/clk_tree_defs.hpp) | `RootClock`, `ModuleClock`, `to_soc()`, `ClockCalSource`, peripheral clock source enums | `soc/{esp32,esp32s2,esp32s3}/include/soc/clk_tree_defs.h` |

---

## 2. Reset, Shutdown Hooks, Heap & Task Defaults ([`system.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/system.hpp))

- **Reset Reasons (`ResetReason`):** Inspect `reset_reason()` at boot to distinguish cold power-on (`PowerOn`), software restart (`Sw`), crash/panic (`Panic`), interrupt/task/other watchdogs (`IntWdt`, `TaskWdt`, `Wdt`), deep sleep wakeup (`DeepSleep`), brownout (`Brownout`), USB/JTAG/SDIO/eFuse resets, power glitch (`PwrGlitch`), and double-exception lockup (`CpuLockup`). (`ResetReason::Ext` is not generated on classic `esp32`.)
- **Shutdown Handlers (`ShutdownHandlerGuard`):**
  - ESP-IDF supports up to **`kMaxShutdownHandlers` (`5`)** registered hooks (`void (*)() noexcept`).
  - Hooks execute in **LIFO order** exclusively inside clean **`restart()`** (both CPUs reset; most peripherals except Wi-Fi/BT/UART0/SPI1/legacy timers are *not* reset). Hooks do **not** run on panics, WDT resets, `system_abort()`, or deep sleep.
  - `ShutdownHandlerGuard` is move-only RAII: `register_handler(fn)` rejects `nullptr` at compile time, rejects duplicates (`Error::invalid_state()`), and returns `Error::no_mem()` if all 5 slots are occupied. Destructor unregisters automatically (unless `.release()`d).
- **Software Abort (`system_abort()`):** `system_abort(zstring_view details)` triggers panic handling and never returns. If called when Flash cache may be disabled (SPI Flash writes, ISR context), pass a DRAM-resident string created with `IDF_CPP_DRAM_STR_LITERAL`.
- **Heap Observers:** `free_heap_size()` returns total allocatable heap (all regions, including PSRAM if enabled; may exceed largest contiguous block), `free_internal_heap_size()` reports internal DRAM only, and `minimum_free_heap_size()` tracks lifetime minimum free heap.
- **Task Defaults (`idf_cpp::sys::task_defaults`):** Exposes priority and stack size constants (`kPrioMin`, `kPrioMax`, `kExtraStackBytes`, `kBtController*`, `kPingStackBytes`), while optional subsystem defaults (`kTimer*`, `kEvent*`, `kTcpip*`, `kMain*`) are Kconfig-guarded so `MINIMAL_BUILD ON` builds without `lwip` or `esp_timer` compile cleanly.

---

## 3. Task Watchdog Timer Architecture ([`task_wdt.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/task_wdt.hpp))

ESP-IDF provides three hardware/system watchdogs:
1. **Interrupt WDT (IWDT):** Uses Timer Group 1 (`MWDT`) on `S0`/`S1`, fed by FreeRTOS tick interrupts (`CONFIG_ESP_INT_WDT`). Detects ISRs or critical sections starving interrupts for `> CONFIG_ESP_INT_WDT_TIMEOUT_MS`.
2. **Task WDT (TWDT):** Uses Timer Group 0 (`MWDT`) on `S0`/`S1` (`kHasTaskWdt == CONFIG_ESP_TASK_WDT_EN`). Monitors subscribed FreeRTOS tasks, CPU idle tasks (`kCoreMask<0, 1>` / `kAllCoresMask`), and granular execution checkpoints (`TaskWdtUser`).
3. **RTC WDT:** Bootloader-to-`app_main` startup watchdog (and panic fallback), configured via bootloader Kconfig.

```mermaid
flowchart LR
    Init["TaskWdt::init(cfg)\n(or CONFIG_ESP_TASK_WDT_INIT=y)"] --> Idle["Idle Tasks\n(idle_core_mask)"]
    Init --> Sub["TaskWdtSubscription::subscribe_current()\n(RAII task handle)"]
    Init --> Usr["TaskWdtUser::create&lt;'name'&gt;()\n(RAII static DRAM string)"]
    Sub -->|"feed() from matching task"| OK["TWDT Fed"]
    Usr -->|"feed() from any task"| OK
    Sub -.->|"timeout"| Trig["TWDT Timeout ISR\n(esp_task_wdt_isr_user_handler)"]
    Trig --> Diag["TaskWdt::print_triggered_tasks()\n(task context, init-guarded)"]
```

### Critical TWDT Safety Rules
- **Uncopied `user_name` Lifetime:** `esp_task_wdt_add_user()` stores the raw `const char*` pointer without copying. Always prefer **`TaskWdtUser::create<"my_worker">()`**, which allocates internal-linkage `static const IDF_CPP_DRAM_ATTR FixedString` storage (safe across multi-TU linking and Flash-cache-disabled panics). Only pass dynamic strings to `create(persistent_name)` if their storage is DRAM-resident and strictly outlives the `TaskWdtUser`.
- **Same-Task `feed()` Check:** `TaskWdtSubscription::feed()` verifies the calling FreeRTOS task matches the subscribed `TaskHandle_t` (`Error::invalid_arg()` otherwise), preventing silent `ESP_ERR_NOT_FOUND` resets of the wrong task.
- **Uninitialized Diagnostics Guard:** `TaskWdt::print_triggered_tasks()` checks `esp_task_wdt_status(nullptr) != ESP_ERR_INVALID_STATE` first, returning `Error::invalid_state()` instead of crashing on a null internal `p_twdt_obj` pointer.
- **Custom ISR Extension:** Define `extern "C" void esp_task_wdt_isr_user_handler(void)` in user code if custom timeout notification is needed; keep it strictly IRAM/ISR-safe (no `ESP_LOGx`, no Flash calls, no heap allocation).

---

## 4. Application & Bootloader Image Descriptors ([`image_desc.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/image_desc.hpp))

- **`AppDescView` (`256 B`, magic `0xABCD5432`):**
  - `AppDescView::current()` reads the running app's `.rodata_desc` in Flash DROM — **valid ONLY while Flash cache is enabled**.
  - For panic handlers, core dumps, or SPI Flash cache-disabled windows, use **`AppDescView::elf_sha256_str()`** (wraps DRAM-resident `app_elf_sha256_str`, length controlled by `CONFIG_APP_RETRIEVE_LEN_ELF_SHA`) or `copy_elf_sha256_hex(buf)` (requires `buf.size() >= 2` so `esp_app_get_elf_sha256` never silently returns `0`).
  - `from_struct()` validates `magic_word`, and `parse_bytes()` performs alignment-safe `memcpy` from raw OTA/flash byte spans. String accessors (`version()`, `project_name()`, `compile_time()`, `compile_date()`, `idf_version()`) use bounded `strnlen()` so malformed images never overread.
- **`BootloaderDescView` (`80 B`, magic `80`):**
  - **Weak-Symbol Caveat:** `BootloaderDescView::current_compiled()` wraps `esp_bootloader_get_description()`, which in application builds resolves to a weak compile-time placeholder matching the app's build metadata — **not** the bootloader flashed in Flash partition `0x1000`/`0x0`. To inspect the actual flashed bootloader at runtime, read flash via `esp_ota_get_bootloader_description()` (`C09`) and pass the buffer to `BootloaderDescView::parse_bytes()`.

---

## 5. Standard I/O VFS, Debug Backtraces & Clock Tree Defs

### Stdio & CDC-ACM VFS ([`stdio.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/stdio.hpp))
- `register_stdio()` mounts `/dev/console` (`kConsoleVfsPath`) onto the configured primary console (`UART`, `USB_SERIAL_JTAG`, `USB_CDC`, or null).
- `StdioDriverGuard::install()` initializes interactive IO buffering and terminal newline translation (`RX=CR`, `TX=CRLF`) and automatically uninstalls on destruction/`.uninstall()`.
- `put_console_char(char)` writes a single character to both primary and secondary consoles.
- On `S1` (`esp32s2`/`esp32s3`) with `CONFIG_VFS_SUPPORT_IO && CONFIG_ESP_CONSOLE_USB_CDC` (`kHasCdcAcmVfs == true`), `CdcAcmVfs` exposes `register_driver()`, `set_rx_line_endings(LineEnding)`, and `set_tx_line_endings(LineEnding)`. Line-ending setters are **not thread-safe** with concurrent `stdin` reads / `stdout` writes. (`esp_vfs_cdcacm.h` is intentionally excluded from `stdio.hpp` to isolate its empty C struct.)
- Note on `Newlib` vs `Picolibc`: under `CONFIG_LIBC_PICOLIBC`, `stdin`/`stdout`/`stderr` are global across all FreeRTOS tasks (do not mutate per-task standard stream pointers).

### Xtensa Stack Backtracing ([`debug.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/debug.hpp))
- `capture_backtrace_start(BacktraceFrame&)` is `IDF_CPP_FORCE_INLINE` and flushes Xtensa register windows into `frame.raw`. **Lifetime rule:** `BacktraceFrame` is valid **only inside the stack frame and scope** of the function that called `capture_backtrace_start()`; never return it up-stack or pass across tasks.
- `next_backtrace_frame()` walks caller frames until `frame.is_last()` or stack corruption (`false`).
- `print_backtrace(max_depth)` and `print_from_frame(max_depth, frame, panic)` require `max_depth > 0`.
- `print_all_tasks_backtrace(max_depth)` is **strictly task-context only** and assumes no tasks are created or deleted concurrently.
- **Excluded / Guarded Legacy APIs:** `esp_set_breakpoint_if_jtag` has no definition in ESP-IDF v6.1 (`Deprecated-Skip`, use `C04` `esp_cpu.h`); `esp_set_watchpoint`/`esp_clear_watchpoint` are deprecated in favor of `C04` `esp_cpu.h`; `libunwind.h` is unimplemented on Xtensa (`kHasLibunwind == false`, `HasLibunwind<>` concept is `false`).

### SoC Clock Tree Definitions ([`clk_tree_defs.hpp`](../../components/idf_cpp_sys/include/idf_cpp/sys/clk_tree_defs.hpp))
- Normalizes `SOC_CLK_*_FREQ_APPROX` into `idf_cpp::Hz` (`kRcFastApproxFreq`, `kRcSlowApproxFreq`, `kRcFastD256ApproxFreq`, `kXtal32kApproxFreq`).
- `ModuleClock` + `is_supported(ModuleClock)` + `to_soc(ModuleClock)` provide a chip-portable enum mapped safely to each chip's distinct `soc_module_clk_t` integer encoding (`Error::not_supported()` for absent clocks like `PllD2` on S2, `PllF80M` on S0/S2, `Apll`/`RefTick` on S3, `TempSensor` on S0).
- `ClockCalSource` normalizes `CLK_CAL_RTC_SLOW` (`0` on ESP32 vs `-1` on S2/S3).
- `SystimerClockSource` is gated on `SOC_SYSTIMER_SUPPORTED` (absent on classic `esp32`), while `LedcClockSource` is active across **all 3 chips** (`esp32`, `esp32s2`, `esp32s3` — S2 adds `Xtal`, S3 drops `RefTick`).

---

## 6. Multi-SoC (`S0` vs. `S1`) Capability Matrix

| Feature / Clock / Console | `esp32` (`S0`) | `esp32s2` (`S1`) | `esp32s3` (`S1`) | C++26 Symbol (`idf_cpp::sys`) |
| :--- | :---: | :---: | :---: | :--- |
| **Phase 2 Verification Status** | `Contract-Verified [Mode B+]` | `Contract-Verified [Mode B+]` | `Contract-Verified [Mode B+]` | Target: `HIL-verified [S0]` / `Compile-verified [S1]` |
| **CPU Cores / TWDT `kAllCoresMask`** | `2` (`0b11`) | `1` (`0b01`) | `2` (`0b11`) | `kAllCoresMask`, `kCoreMask<...>` |
| **`RC_FAST` / `RC_SLOW` Approx** | `8.5 MHz` / `150 kHz` | `8.5 MHz` / `90 kHz` | `17.5 MHz` / `136 kHz` | `kRcFastApproxFreq`, `kRcSlowApproxFreq` |
| **XTAL Options (`XtalFreqMHz`)** | `Auto`, `24M`, `26M`, `40M` | `40M` | `32M`, `40M` | `XtalFreqMHz` |
| **`APLL` (`RootClockCircuit` / `ModuleClock`)** | Supported | Supported | **Absent** | `RootClockCircuit::Apll`, `to_soc()` |
| **`PLL_D2` / `PLL_F80M` (`ModuleClock`)** | `PllD2` only | **Neither** | Both (`PllD2`, `PllF80M`) | `is_supported(ModuleClock)` |
| **`RTC_FAST` Default Clock** | `XtalD4` (`XTAL/4`) | `XtalD4` (`XTAL/4`) | `XtalD2` (`XTAL/2`) | `RtcFastClockSource` |
| **`LEDC` Clocks (`LedcClockSource`)** | `Apb`, `RcFast`, `RefTick` | `Apb`, `RcFast`, `RefTick`, `Xtal` | `Apb`, `RcFast`, `Xtal` | `LedcClockSource` |
| **`DAC` / `MCPWM` / `SDMMC` Clocks** | DAC + MCPWM + SDMMC | DAC only | MCPWM + SDMMC + CAM | Gated `*ClockSource` enums |
| **`Systimer` / `TempSensor` / `GlitchFilter`** | **Absent** | Supported | Supported | Gated `*ClockSource` enums |
| **USB-OTG ROM CDC-ACM VFS** | **Absent** | Supported (`kHasCdcAcmVfs`) | Supported (`kHasCdcAcmVfs`) | `CdcAcmVfs` |
| **Xtensa `libunwind`** | `false` | `false` | `false` | `kHasLibunwind`, `HasLibunwind<>` |

---

## 7. Complete `sdkconfig` (`CONFIG_*`) Reference

| Option | Default / Notes | Effect on `idf_cpp::sys` |
| :--- | :--- | :--- |
| `CONFIG_ESP_TASK_WDT_EN` | `y` | Enables TWDT compilation (`idf_cpp::sys::kHasTaskWdt`) |
| `CONFIG_ESP_TASK_WDT_INIT` | `y` | Auto-initializes TWDT at boot; disable if managing lifecycle solely via `TaskWdt::init()` |
| `CONFIG_ESP_TASK_WDT_TIMEOUT_S` | `5` (1–60 s) | Initial TWDT timeout if auto-initialized |
| `CONFIG_ESP_TASK_WDT_PANIC` | `n` | Triggers panic instead of warning log on TWDT timeout |
| `CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0` / `CPU1` | `y` | Auto-subscribes core 0/1 idle tasks at startup |
| `CONFIG_ESP_INT_WDT` / `CONFIG_ESP_INT_WDT_TIMEOUT_MS` | `y` / `300` ms (`800` PSRAM) | Interrupt watchdog enable and timeout |
| `CONFIG_APP_RETRIEVE_LEN_ELF_SHA` | `9` (hex chars + NUL) | Length of DRAM-safe `AppDescView::elf_sha256_str()` |
| `CONFIG_APP_PROJECT_VER_FROM_CONFIG` / `CONFIG_APP_PROJECT_VER` | `n` / `"1"` | Overrides `AppDescView::version()` from sdkconfig |
| `CONFIG_ESP_CONSOLE_UART_DEFAULT` / `CUSTOM` / `USB_CDC` / `USB_SERIAL_JTAG` / `NONE` | `UART_DEFAULT` | Primary VFS console backend registered by `register_stdio()` |
| `CONFIG_VFS_SUPPORT_IO` | `y` (unless stripped) | Required alongside `CONFIG_ESP_CONSOLE_USB_CDC` for `CdcAcmVfs` |
| `CONFIG_ESP_SYSTEM_PANIC_*` | `PRINT_REBOOT` | Panic action (`PRINT_HALT`, `PRINT_REBOOT`, `SILENT_REBOOT`, `GDBSTUB`) |
| `CONFIG_ESP_SYSTEM_IN_IRAM` | **`y` (Mandatory on S0/S1)** | Places panic/abort/system routines in IRAM (`AGENTS.md` §3.7) |

---

## 8. Idiomatic C++26 Recipes

```cpp
#include "idf_cpp/core/core.hpp"
#include "idf_cpp/sys/sys.hpp"

IDF_CPP_DRAM_STR_LITERAL(kAbortMsg, "Fatal hardware state");

void system_smoke() noexcept {
    if (idf_cpp::sys::reset_reason() == idf_cpp::sys::ResetReason::TaskWdt) {
        (void)idf_cpp::sys::TaskWdt::print_triggered_tasks([](std::string_view line) noexcept {
            idf_cpp::log::info("TWDT", "%.*s", static_cast<int>(line.size()), line.data());
        });
    }

    auto guard = idf_cpp::sys::ShutdownHandlerGuard::register_handler([]() noexcept {
        // Flushes state cleanly before esp_restart().
    });
    if (!guard.has_value()) {
        idf_cpp::sys::system_abort(kAbortMsg);
    }

    if (auto user = idf_cpp::sys::TaskWdtUser::create<"sensor_poll">(); user.has_value()) {
        (void)user->feed();
    }

    const auto app = idf_cpp::sys::AppDescView::current();
    idf_cpp::log::info("SYS", "App=%.*s SHA=%s",
                   static_cast<int>(app.project_name().size()), app.project_name().data(),
                   idf_cpp::sys::AppDescView::elf_sha256_str().c_str());
}
```
