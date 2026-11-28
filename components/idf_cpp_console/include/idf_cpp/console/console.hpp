#pragma once

/**
 * @file console.hpp
 * @brief Umbrella public header for `idf_cpp_console`, RAII `ConsoleSession`, and typestate `Repl<StateTag>`.
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <concepts>
#include <optional>
#include <span>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "esp_console.h"
#include "idf_cpp/console/command.hpp" // IWYU pragma: export
#include "idf_cpp/console/types.hpp"   // IWYU pragma: export
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/handle.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/string_and_bytes.hpp"
#include "sdkconfig.h" // IWYU pragma: keep

namespace idf_cpp::console {

/**
 * @brief Move-only RAII singleton owner for `esp_console_init()` / `esp_console_deinit()`.
 *
 * Contracts:
 * - Mutually exclusive with `Repl` (which initializes and owns the console subsystem itself).
 * - `create()` validates `max_cmdline_length > 0 && max_cmdline_args > 0` (`Error::invalid_arg()`).
 * - `register_command()` dispatches uniformly via `func_w_context` (or deregisters prior
 *   registrations) to eliminate ESP-IDF's `commands.c` dual-dispatch bug on re-registration (`ARB-005`).
 * - `run()` is NOT thread-safe (`esp_console_run()` shares global `s_tmp_line_buf`).
 */
IDF_CPP_EXPORT class [[nodiscard]] ConsoleSession {
public:
    ConsoleSession() noexcept = default;
    ConsoleSession(const ConsoleSession &) = delete("ConsoleSession owns the global console singleton");
    ConsoleSession &operator=(const ConsoleSession &) =
        delete("ConsoleSession owns the global console singleton");

    ConsoleSession(ConsoleSession &&other) noexcept;
    ConsoleSession &operator=(ConsoleSession &&other) noexcept;
    ~ConsoleSession() noexcept;

    [[nodiscard]] static Result<ConsoleSession> create(const ConsoleConfig &config = {}) noexcept;

    [[nodiscard]] Status deinit() noexcept;
    [[nodiscard]] bool is_active() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

    [[nodiscard]] Status register_command(const Command &cmd) noexcept;
    [[nodiscard]] Result<ScopedCommand> register_scoped_command(const Command &cmd) noexcept;
    [[nodiscard]] Status deregister_command(zstring_view name) noexcept;

    [[nodiscard]] Status register_help_command() noexcept;
    [[nodiscard]] Status deregister_help_command() noexcept;
    [[nodiscard]] Status set_help_verbose_level(HelpVerboseLevel level) noexcept;

    /// Parses and executes `cmdline`; returns command exit status. @warning Not thread-safe.
    [[nodiscard]] Result<int> run(zstring_view cmdline) noexcept;

    /**
     * @brief Splits `mutable_line` in-place into argument pointers written to `argv_out`.
     *
     * Reserves the final slot of `argv_out` for a trailing `nullptr` terminator per
     * `esp_console_split_argv()` and returns the populated subspan of `argc` pointers.
     */
    [[nodiscard]] static std::span<char *> split_argv(std::span<char> mutable_line,
                                                      std::span<char *> argv_out) noexcept;

    static void get_completion(zstring_view buf, linenoiseCompletions *lc) noexcept;
    [[nodiscard]] static std::optional<HintView> get_hint(zstring_view buf) noexcept;

private:
    explicit ConsoleSession(bool active) noexcept;

    bool active_{false};
};

// ---------------------------------------------------------------------------
// Typestate REPL (`ReplInitializedState` -> `ReplRunningState`)
// ---------------------------------------------------------------------------

IDF_CPP_EXPORT struct ReplInitializedState {};
IDF_CPP_EXPORT struct ReplRunningState {};

/**
 * @brief HandleTraits for `esp_console_repl_t*` with state-aware teardown (`ARB-005`).
 *
 * When `kHasStoppableRepl` (`CONFIG_VFS_SUPPORT_SELECT=y`), `destroy(ReplRunningState, ...)`
 * calls `esp_console_stop_repl()` cleanly instead of direct `repl->del()` (which risks task UAF).
 */
IDF_CPP_EXPORT struct ReplTraits {
    using Pointer = esp_console_repl_t *;

    [[nodiscard]] static constexpr Pointer invalid() noexcept { return nullptr; }
    static void destroy(Pointer repl) noexcept;
    static void destroy(ReplInitializedState, Pointer repl) noexcept;
    static void destroy(ReplRunningState, Pointer repl) noexcept;
};

static_assert(HandleTraits<ReplTraits>, "ReplTraits must satisfy idf_cpp::HandleTraits");

/**
 * @brief Move-only typestate owner for an ESP-IDF console REPL (`Initialized` -> `Running`).
 *
 * Contracts:
 * - Mutually exclusive with `ConsoleSession`.
 * - Clean stop (`stop()` or destroying `Repl<ReplRunningState>`) requires `kHasStoppableRepl`
 *   (`CONFIG_VFS_SUPPORT_SELECT=y`). When disabled, `stop()` returns `Error::not_supported()` and
 *   destructor teardown falls back with task-shutdown caveats.
 * - @warning Do not destroy an unstarted `Repl<ReplInitializedState>` if `start()` will never
 *   be called: the underlying ESP-IDF REPL task sits blocked on `ulTaskNotifyTake()` until started.
 */
IDF_CPP_EXPORT template <typename StateTag = ReplInitializedState>
    requires(std::same_as<StateTag, ReplInitializedState> ||
             std::same_as<StateTag, ReplRunningState>)
class [[nodiscard]] Repl {
public:
    Repl() noexcept = default;
    Repl(const Repl &) = delete("Repl is move-only to enforce single FSM state ownership");
    Repl &operator=(const Repl &) =
        delete("Repl is move-only to enforce single FSM state ownership");
    Repl(Repl &&) noexcept = default;
    Repl &operator=(Repl &&) noexcept = default;
    ~Repl() noexcept = default;

    [[nodiscard]] static Result<Repl<ReplInitializedState>>
    create_stdio(const ReplConfig &config = {}) noexcept
        requires std::same_as<StateTag, ReplInitializedState>;

#if (defined(CONFIG_ESP_CONSOLE_UART_DEFAULT) && (CONFIG_ESP_CONSOLE_UART_DEFAULT)) || \
    (defined(CONFIG_ESP_CONSOLE_UART_CUSTOM) && (CONFIG_ESP_CONSOLE_UART_CUSTOM))
    [[nodiscard]] static Result<Repl<ReplInitializedState>>
    create_uart(const UartDevConfig &dev_config, const ReplConfig &config = {}) noexcept
        requires std::same_as<StateTag, ReplInitializedState>;
#endif

#if defined(CONFIG_ESP_CONSOLE_USB_CDC) && (CONFIG_ESP_CONSOLE_USB_CDC)
    [[nodiscard]] static Result<Repl<ReplInitializedState>>
    create_usb_cdc(const ReplConfig &config = {}) noexcept
        requires std::same_as<StateTag, ReplInitializedState>;
#endif

#if defined(CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG) && (CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG)
    [[nodiscard]] static Result<Repl<ReplInitializedState>>
    create_usb_serial_jtag(const ReplConfig &config = {}) noexcept
        requires std::same_as<StateTag, ReplInitializedState>;
#endif

    [[nodiscard]] Result<Repl<ReplRunningState>> start() && noexcept
        requires std::same_as<StateTag, ReplInitializedState>;

    auto start() &
        requires std::same_as<StateTag, ReplInitializedState>
    = delete("Repl::start requires std::move(repl) to transition from Initialized to Running");

    [[nodiscard]] Status stop() && noexcept
        requires std::same_as<StateTag, ReplRunningState>;

    auto stop() &
        requires std::same_as<StateTag, ReplRunningState>
    = delete("Repl::stop requires std::move(repl) to consume the running REPL");

    [[nodiscard]] esp_console_repl_t *native_handle() const noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    explicit Repl(TypestateHandle<ReplTraits, StateTag> handle) noexcept;

    template <typename OtherTag>
        requires(std::same_as<OtherTag, ReplInitializedState> ||
                 std::same_as<OtherTag, ReplRunningState>)
    friend class Repl;

    TypestateHandle<ReplTraits, StateTag> handle_{};
};

} // namespace idf_cpp::console
