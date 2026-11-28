# `idf_cpp::console` (`idf_cpp_console`) — Self-Contained Developer Reference

> **Status & Verification Tiers (`ADR-008`):**
> - **Current Phase 2 Status:** **`Contract-Verified [Mode B+]`** (public C++26 headers & Tier-A contracts syntax/IWYU/strip-verified across `esp32`, `esp32s2`, `esp32s3`; out-of-line `src/*.cpp` implementations land in Phase 6).
> - **Target Verification Tiers:** Classic `esp32` (`S0`: planned `HIL-verified [S0]` + `QEMU-verified`), `esp32s2` (`S1`: `Compile-verified [S1]`), `esp32s3` (`S1`: `Compile-verified [S1]` + planned `QEMU-verified`).

This guide is **100% self-contained**: it covers ESP-IDF's interactive command dispatcher (`esp_console`), `linenoise` line editing/completion/hints, `argtable3` lifetime rules, argument splitting, and the typestate REPL lifecycle across UART, stdio, USB-CDC, and USB-Serial-JTAG. Individual method contracts live in [`include/idf_cpp/console/*.hpp`](../../components/idf_cpp_console/include/idf_cpp/console/console.hpp) and are linked rather than duplicated here.

---

## 1. Component Integration & Header Topology

```cmake
idf_component_register(
    SRCS "app_main.cpp"
    REQUIRES idf_cpp_console
)
```

`idf_cpp_console` requires `idf_cpp_core` and `console` independently of `idf_cpp_sys` (`ARB-009`).

| Header | Primary Abstractions | Source C Headers Wrapped |
| :--- | :--- | :--- |
| [`console.hpp`](../../components/idf_cpp_console/include/idf_cpp/console/console.hpp) | Umbrella re-export (`// IWYU pragma: export`) + `ConsoleSession`, `Repl<StateTag>`, `ReplTraits` | `esp_console.h` |
| [`types.hpp`](../../components/idf_cpp_console/include/idf_cpp/console/types.hpp) | `kHasStoppableRepl`, `HelpVerboseLevel`, `ConsoleConfig`, `ReplConfig`, `HintView`, `UartDevConfig` | `esp_console.h`, `esp_stdio_cli_config.h`, `esp_heap_caps.h` |
| [`command.hpp`](../../components/idf_cpp_console/include/idf_cpp/console/command.hpp) | `CommandFn`, `ContextCommandFn`, `Command`, `ScopedCommand` | `esp_console.h` (`esp_console_cmd_t` semantics) |

---

## 2. Two Operating Modes: `ConsoleSession` vs. `Repl<StateTag>`

ESP-IDF's `console` subsystem manages a single global command registry and line buffer (`esp_console_init()` / `esp_console_deinit()`). **`ConsoleSession` and `Repl` are strictly mutually exclusive** — `Repl` initializes and owns `esp_console` internally while running an interactive `linenoise` background task.

### Mode A: Low-Level `ConsoleSession` ([`console.hpp`](../../components/idf_cpp_console/include/idf_cpp/console/console.hpp))
Use `ConsoleSession` when integrating with a custom input loop (`fgets`, sockets, BLE/UART parser, or manual `linenoise` callbacks):
- `ConsoleSession::create(ConsoleConfig)` validates `max_cmdline_length > 0 && max_cmdline_args > 0` (`Error::invalid_arg()`), avoiding zero-size allocation traps in `esp_console_init()`.
- `run(zstring_view cmdline)` splits arguments and dispatches the matching registered command, returning its integer exit status inside `Result<int>`.
  - **Concurrency Warning:** `esp_console_run()` uses a shared static line buffer (`s_tmp_line_buf`) and is **not thread-safe**. Serialize calls across tasks.
- `split_argv(mutable_line, argv_out)` tokenizes whitespace, double-quoted arguments (`"a b"`), and escapes (`\ `, `\\`, `\"`) in-place, reserving the final `argv_out` slot for `nullptr` and returning the populated subspan of `argc` pointers.
- `get_completion()` and `get_hint()` integrate directly with `linenoise` completion and hint callbacks (`HintView`).

### Mode B: Typestate `Repl<StateTag>` ([`console.hpp`](../../components/idf_cpp_console/include/idf_cpp/console/console.hpp))

```mermaid
stateDiagram-v2
    [*] --> Initialized: "Repl::create_stdio() / create_uart() / create_usb_*()"
    Initialized --> Running: "std::move(repl).start() -> Repl&lt;ReplRunningState&gt;"
    Running --> Stopped: "std::move(repl).stop() (requires kHasStoppableRepl)"
    Running --> Stopped: "~Repl&lt;ReplRunningState&gt;() -> esp_console_stop_repl()"
    Initialized --> WarnLeak: "~Repl&lt;ReplInitializedState&gt;() (WARNING: unstarted task blocked in ulTaskNotifyTake)"
```

#### Critical `Repl` Lifecycle Contracts (`ARB-005`, `ARB-009`)
1. **Canonical Backend (`create_stdio`):** `Repl<ReplInitializedState>::create_stdio(ReplConfig)` attaches to whichever primary stdio backend was configured via Kconfig (`esp_stdio`). Backend-specific factories (`create_uart`, `create_usb_cdc`, `create_usb_serial_jtag`) are Kconfig-gated; note `create_usb_cdc` and `create_usb_serial_jtag` omit ESP-IDF's empty C structs (`sizeof == 0` in C vs `1` in C++) and take only `const ReplConfig&`.
2. **`CONFIG_VFS_SUPPORT_SELECT` Stoppability (`kHasStoppableRepl`):** ESP-IDF's `esp_console_stop_repl()` is a linker opt-in defined in `esp_console_repl_internal.c` **only when `CONFIG_VFS_SUPPORT_SELECT=y`**. Calling `repl->del()` directly while the REPL task is blocked reading `stdin` causes task use-after-free. When `kHasStoppableRepl == true`, `stop()` and `~Repl<ReplRunningState>()` route through `esp_console_stop_repl()`; when `kHasStoppableRepl == false`, `stop()` returns `Error::not_supported()` (never destroy a running REPL without `CONFIG_VFS_SUPPORT_SELECT=y`).
3. **Do Not Abandon Unstarted `Repl<ReplInitializedState>`:** Once created, the REPL background task waits in `ulTaskNotifyTake()` until `start()` is invoked. Always transition to `ReplRunningState` via `std::move(repl).start()`.
4. **Prompt Length Limit:** `ReplConfig::prompt` is copied into an internal `CONSOLE_PROMPT_MAX_LEN` (`32 B` including NUL) buffer and truncated past 31 characters; `std::nullopt` defaults to `"esp> "`.
5. **USB Serial/JTAG Secondary Console Note:** On `S1` (`esp32s3`), disable `CONFIG_ESP_CONSOLE_SECONDARY_USB_SERIAL_JTAG` when using an interactive REPL over primary UART/USB-CDC, or select `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG` as primary for bidirectional REPL input.

---

## 3. Command Registration & Critical Lifetime Rules ([`command.hpp`](../../components/idf_cpp_console/include/idf_cpp/console/command.hpp))

- **Compile-Time Callback Mutual Exclusion:** Construct commands exclusively via:
  - `Command::stateless(name, fn, help, hint, argtable)` (`int (*)(int, char**) noexcept`)
  - `Command::with_context(name, fn, ctx, help, hint, argtable)` (`int (*)(void*, int, char**) noexcept`)
  - `Command::typed<Ctx, Fn>(name, ctx_lvalue, help, hint, argtable)` (type-safe lvalue context binding; rvalues and `nullptr` handlers are `= delete`d at compile time)
- **Uniform Context Dispatch (`ARB-005`):** ESP-IDF `commands.c` fails to clear `func` when re-registering a command with `func_w_context` (or vice versa), causing `esp_console_run()` to invoke **both** handlers! `ConsoleSession::register_command()` eliminates this trap by normalizing dispatch via `func_w_context` / deregistering prior entries before re-registration.
- **CRITICAL LIFETIME CONTRACT (`commands.c:154,288`):** `name` (must be non-empty, no spaces), `help`, `context`, **and `argtable`** pointers MUST remain valid until the command is deregistered (`deregister_command()` / `ScopedCommand` destruction) or the `ConsoleSession` / `Repl` is destroyed. ESP-IDF's `help` command dereferences `argtable` dynamically at runtime—never pass stack-local `argtable` structs!
- **RAII Deregistration (`ScopedCommand`):** `register_scoped_command(cmd)` returns a move-only `ScopedCommand` that deregisters the command on scope exit. Destroy all `ScopedCommand` guards **before** tearing down the `ConsoleSession` or `Repl`.

---

## 4. Multi-SoC (`S0` vs. `S1`) Capability Matrix

| Transport / Feature | `esp32` (`S0`) | `esp32s2` (`S1`) | `esp32s3` (`S1`) | C++26 Factory / Trait |
| :--- | :---: | :---: | :---: | :--- |
| **Phase 2 Verification Status** | `Contract-Verified [Mode B+]` | `Contract-Verified [Mode B+]` | `Contract-Verified [Mode B+]` | Target: `HIL-verified [S0]` / `Compile-verified [S1]` |
| **`ConsoleSession` + `Repl::create_stdio()`** | Supported | Supported | Supported | Always available |
| **UART REPL (`create_uart`)** | `CONFIG_ESP_CONSOLE_UART_*` | `CONFIG_ESP_CONSOLE_UART_*` | `CONFIG_ESP_CONSOLE_UART_*` | `Repl::create_uart(UartDevConfig, ReplConfig)` |
| **USB-OTG ROM CDC REPL (`create_usb_cdc`)** | **Absent** | `CONFIG_ESP_CONSOLE_USB_CDC` | `CONFIG_ESP_CONSOLE_USB_CDC` | `Repl::create_usb_cdc(ReplConfig)` |
| **USB-Serial-JTAG REPL (`create_usb_serial_jtag`)** | **Absent** | **Absent** | `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG` | `Repl::create_usb_serial_jtag(ReplConfig)` |
| **Clean `Repl::stop()` (`esp_console_stop_repl`)** | `CONFIG_VFS_SUPPORT_SELECT=y` | `CONFIG_VFS_SUPPORT_SELECT=y` | `CONFIG_VFS_SUPPORT_SELECT=y` | `kHasStoppableRepl` |

---

## 5. Complete `sdkconfig` (`CONFIG_*`) Reference

| Option | Default / Notes | Effect on `idf_cpp::console` |
| :--- | :--- | :--- |
| `CONFIG_CONSOLE_SORTED_HELP` | `n` | `y` prints registered commands alphabetically in `help`; `n` prints in registration order |
| `CONFIG_VFS_SUPPORT_SELECT` | `y` (when VFS enabled) | Required for `kHasStoppableRepl` (`Repl::stop()` / clean `~Repl<ReplRunningState>()`) |
| `CONFIG_ESP_CONSOLE_UART_DEFAULT` / `CUSTOM` | `UART_DEFAULT` | Enables `UartDevConfig` and `Repl::create_uart()` |
| `CONFIG_ESP_CONSOLE_USB_CDC` | `n` (`S1` only) | Enables `Repl::create_usb_cdc()` (incompatible with TinyUSB) |
| `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG` | `n` (`esp32s3`) | Enables `Repl::create_usb_serial_jtag()` |
| `CONFIG_ESP_CONSOLE_UART_NUM` / `BAUDRATE` / `TX_GPIO` / `RX_GPIO` | `0` / `115200` / `-1` / `-1` | Populates `UartDevConfig::defaults()` |
| `CONFIG_ESP_CONSOLE_SECONDARY_USB_SERIAL_JTAG` | `y` (`S1` `esp32s3`) | Output-only secondary console; disable for clean interactive REPL |

---

## 6. Idiomatic C++26 Recipes

```cpp
#include "idf_cpp/console/console.hpp"
#include "idf_cpp/core/core.hpp"

struct DeviceState {
    uint32_t counter{0};
};

int cmd_inc(DeviceState &state, int /*argc*/, char ** /*argv*/) noexcept {
    ++state.counter;
    idf_cpp::log::info("CLI", "counter=%lu", static_cast<unsigned long>(state.counter));
    return 0;
}

void console_example() noexcept {
    static DeviceState state{};

    auto session = idf_cpp::console::ConsoleSession::create({
        .max_cmdline_length = idf_cpp::Bytes{256U},
        .max_cmdline_args = 16U,
    });
    if (!session.has_value()) {
        return;
    }

    const auto cmd = idf_cpp::console::Command::typed<DeviceState, cmd_inc>(
        "inc", state, "Increment persistent counter");
    auto scoped = session->register_scoped_command(cmd);
    if (!scoped.has_value()) {
        return;
    }

    (void)session->register_help_command();
    (void)session->set_help_verbose_level(idf_cpp::console::HelpVerboseLevel::Detailed);
    (void)session->run("inc");
}
```
