#pragma once

/**
 * @file types.hpp
 * @brief Console configuration aggregates, REPL config, hint view, and Kconfig-gated UART console settings.
 *
 * Intentionally omits empty `esp_console_dev_usb_cdc_config_t` /
 * `esp_console_dev_usb_serial_jtag_config_t` structs to prevent C/C++ `sizeof` ABI hazards (`ARB-009`).
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "freertos/task.h"
#include "esp_console.h"
#include "esp_heap_caps.h"
#include "esp_stdio_cli_config.h" // IWYU pragma: keep
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/string_and_bytes.hpp"
#include "idf_cpp/core/traits_and_units.hpp"
#include "sdkconfig.h" // IWYU pragma: keep

namespace idf_cpp::console {

#if defined(CONFIG_VFS_SUPPORT_SELECT) && (CONFIG_VFS_SUPPORT_SELECT)
IDF_CPP_EXPORT inline constexpr bool kHasStoppableRepl = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasStoppableRepl = false;
#endif

/// Help output verbosity wrapping `esp_console_help_verbose_level_e` (omits `MAX_NUM` sentinel).
IDF_CPP_EXPORT enum class HelpVerboseLevel : uint8_t {
    Brief = ESP_CONSOLE_HELP_VERBOSE_LEVEL_0,
    Detailed = ESP_CONSOLE_HELP_VERBOSE_LEVEL_1,
};

/// Declaration-order configuration aggregate wrapping `esp_console_config_t`.
IDF_CPP_EXPORT struct ConsoleConfig {
    Bytes max_cmdline_length{256U};
    std::size_t max_cmdline_args{32U};
    uint32_t heap_alloc_caps{MALLOC_CAP_DEFAULT};
    int hint_color{39};
    bool hint_bold{false};
};

/**
 * @brief Declaration-order REPL configuration aggregate wrapping `esp_console_repl_config_t`.
 *
 * Contracts:
 * - `history_save_path` and `prompt` (if set) must remain null-terminated and outlive REPL setup.
 * - `prompt` is truncated internally at `CONSOLE_PROMPT_MAX_LEN` (32 bytes including NUL);
 *   `std::nullopt` selects the default `"esp> "` prompt.
 * - `max_cmdline_length == 0` / `max_cmdline_args == 0` select IDF defaults (`256` / `32`).
 */
IDF_CPP_EXPORT struct ReplConfig {
    uint32_t max_history_len{32U};
    std::optional<zstring_view> history_save_path{};
    Bytes task_stack_size{4096U};
    UBaseType_t task_priority{2U};
    BaseType_t task_core_id{static_cast<BaseType_t>(tskNO_AFFINITY)};
    std::optional<zstring_view> prompt{};
    std::size_t max_cmdline_length{0U};
    std::size_t max_cmdline_args{0U};
};

IDF_CPP_EXPORT struct HintView {
    std::string_view text{};
    int color{39};
    bool bold{false};
};

#if (defined(CONFIG_ESP_CONSOLE_UART_DEFAULT) && (CONFIG_ESP_CONSOLE_UART_DEFAULT)) || \
    (defined(CONFIG_ESP_CONSOLE_UART_CUSTOM) && (CONFIG_ESP_CONSOLE_UART_CUSTOM))

/// UART device configuration for `Repl::create_uart()` (declaration-order aggregate).
IDF_CPP_EXPORT struct UartDevConfig {
    int channel{0};
    Baud baud_rate{115200U};
    GpioPin tx_pin{GpioPin::nc()};
    GpioPin rx_pin{GpioPin::nc()};

    [[nodiscard]] static constexpr UartDevConfig defaults() noexcept {
        const esp_console_dev_uart_config_t raw = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
        return UartDevConfig{
            .channel = raw.channel,
            .baud_rate = Baud{static_cast<uint32_t>(raw.baud_rate)},
            .tx_pin = GpioPin{static_cast<int32_t>(raw.tx_gpio_num)},
            .rx_pin = GpioPin{static_cast<int32_t>(raw.rx_gpio_num)},
        };
    }
};

#endif

} // namespace idf_cpp::console
