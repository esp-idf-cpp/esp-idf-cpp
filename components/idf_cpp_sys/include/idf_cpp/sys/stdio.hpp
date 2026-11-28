#pragma once

/**
 * @file stdio.hpp
 * @brief Standard I/O VFS registration, RAII default IO driver guard, and Kconfig-gated CDC-ACM VFS controls.
 *
 * Intentionally excludes `esp_vfs_cdcacm.h` / `esp_vfs_common.h` from public headers to avoid
 * empty-struct C/C++ ABI hazards (`ARB-009`).
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <cstdint>

#include "esp_stdio.h"
#include "esp_stdio_cli_config.h" // IWYU pragma: keep
#include "esp_system_console.h"   // IWYU pragma: keep
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/string_and_bytes.hpp"
#include "sdkconfig.h" // IWYU pragma: keep

namespace idf_cpp::sys {

IDF_CPP_EXPORT inline constexpr zstring_view kConsoleVfsPath{ESP_VFS_DEV_CONSOLE};

/// Line ending conversion mode matching `esp_line_endings_t`.
IDF_CPP_EXPORT enum class LineEnding : uint8_t {
    CrLf = 0,
    Cr = 1,
    Lf = 2,
};

IDF_CPP_EXPORT [[nodiscard]] Status register_stdio() noexcept;

/// Outputs a single character to the configured primary and secondary consoles.
IDF_CPP_EXPORT void put_console_char(char ch) noexcept;

/**
 * @brief Move-only RAII owner for `esp_stdio_install_io_driver()` / `esp_stdio_uninstall_io_driver()`.
 *
 * `install()` configures interactive terminal line endings (RX=CR, TX=CRLF).
 */
IDF_CPP_EXPORT class [[nodiscard]] StdioDriverGuard {
public:
    StdioDriverGuard() noexcept = default;
    StdioDriverGuard(const StdioDriverGuard &) = delete("StdioDriverGuard is move-only");
    StdioDriverGuard &operator=(const StdioDriverGuard &) = delete("StdioDriverGuard is move-only");

    StdioDriverGuard(StdioDriverGuard &&other) noexcept;
    StdioDriverGuard &operator=(StdioDriverGuard &&other) noexcept;
    ~StdioDriverGuard() noexcept;

    [[nodiscard]] static Result<StdioDriverGuard> install() noexcept;

    void uninstall() noexcept;
    [[nodiscard]] bool is_installed() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    explicit StdioDriverGuard(bool installed) noexcept;

    bool installed_{false};
};

#if defined(CONFIG_VFS_SUPPORT_IO) && (CONFIG_VFS_SUPPORT_IO) && \
    defined(CONFIG_ESP_CONSOLE_USB_CDC) && (CONFIG_ESP_CONSOLE_USB_CDC)
IDF_CPP_EXPORT inline constexpr bool kHasCdcAcmVfs = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasCdcAcmVfs = false;
#endif

#if defined(CONFIG_VFS_SUPPORT_IO) && (CONFIG_VFS_SUPPORT_IO) && \
    defined(CONFIG_ESP_CONSOLE_USB_CDC) && (CONFIG_ESP_CONSOLE_USB_CDC)

/**
 * @brief USB-OTG ROM CDC-ACM VFS driver controls (`/dev/cdcacm`, S1 `esp32s2`/`esp32s3`).
 */
IDF_CPP_EXPORT struct CdcAcmVfs {
    [[nodiscard]] static Status register_driver() noexcept;

    /// @warning Not thread-safe with concurrent `stdin` reads.
    static void set_rx_line_endings(LineEnding mode) noexcept;

    /// @warning Not thread-safe with concurrent `stdout` writes.
    static void set_tx_line_endings(LineEnding mode) noexcept;
};

#endif

} // namespace idf_cpp::sys
