#pragma once

/**
 * @file image_desc.hpp
 * @brief Non-owning views and alignment-safe byte parsers for `esp_app_desc_t` and `esp_bootloader_desc_t`.
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "esp_app_desc.h"
#include "esp_bootloader_desc.h"
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/string_and_bytes.hpp"

namespace idf_cpp::sys {

IDF_CPP_EXPORT inline constexpr uint32_t kAppDescMagicWord = ESP_APP_DESC_MAGIC_WORD;
IDF_CPP_EXPORT inline constexpr uint8_t kBootloaderDescMagicByte = ESP_BOOTLOADER_DESC_MAGIC_BYTE;

/**
 * @brief Non-owning read-only view over a validated `esp_app_desc_t`.
 *
 * Contracts:
 * - `current()` reads `.rodata_desc` in Flash DROM and is valid ONLY while Flash cache is enabled.
 * - For panic / cache-disabled diagnostics, use DRAM-resident `elf_sha256_str()`.
 * - String accessors use bounded `strnlen()` so unterminated buffers never overread.
 */
IDF_CPP_EXPORT class AppDescView {
public:
    /// Cache-enabled contexts only (Flash DROM); returns the running application descriptor.
    [[nodiscard]] static AppDescView current() noexcept;

    /// Validates `desc.magic_word == kAppDescMagicWord` (returns `Error::invalid_arg()` on mismatch).
    [[nodiscard]] static Result<AppDescView> from_struct(const esp_app_desc_t &desc) noexcept;

    /// Alignment-safe `memcpy` parser + magic check from raw 256-byte image span.
    [[nodiscard]] static Result<esp_app_desc_t>
    parse_bytes(std::span<const std::byte, sizeof(esp_app_desc_t)> raw) noexcept;

    [[nodiscard]] std::string_view version() const noexcept;
    [[nodiscard]] std::string_view project_name() const noexcept;
    [[nodiscard]] std::string_view compile_time() const noexcept;
    [[nodiscard]] std::string_view compile_date() const noexcept;
    [[nodiscard]] std::string_view idf_version() const noexcept;
    [[nodiscard]] uint32_t secure_version() const noexcept;
    [[nodiscard]] std::span<const uint8_t, 32> app_elf_sha256() const noexcept;
    [[nodiscard]] uint16_t min_efuse_blk_rev_full() const noexcept;
    [[nodiscard]] uint16_t max_efuse_blk_rev_full() const noexcept;
    [[nodiscard]] uint8_t mmu_page_size_log2() const noexcept;
    [[nodiscard]] uint8_t spi_flash_mode() const noexcept;
    [[nodiscard]] const esp_app_desc_t &raw() const noexcept;

    /// DRAM-resident null-terminated hex ELF SHA256 (`CONFIG_APP_RETRIEVE_LEN_ELF_SHA`); safe with cache disabled.
    [[nodiscard]] static zstring_view elf_sha256_str() noexcept;

    /**
     * @brief Formats full or truncated ELF SHA256 hex into `dst` (always NUL-terminated).
     *
     * Rejects `dst.size() < 2` with `Error::invalid_size()` (underlying C API returns 0).
     * Returned `std::string_view` excludes the trailing NUL terminator.
     */
    [[nodiscard]] static Result<std::string_view> copy_elf_sha256_hex(std::span<char> dst) noexcept;

private:
    explicit AppDescView(const esp_app_desc_t &desc) noexcept;

    const esp_app_desc_t *desc_;
};

/**
 * @brief Non-owning read-only view over a validated `esp_bootloader_desc_t`.
 *
 * @warning `current_compiled()` wraps `esp_bootloader_get_description()`, which in
 *          application builds is a weak compile-time symbol reflecting app config rather
 *          than the flashed second-stage bootloader binary. To inspect the flashed
 *          bootloader at runtime, read flash via `esp_ota_get_bootloader_description()` (`C09`)
 *          or parse flash bytes with `parse_bytes()`.
 */
IDF_CPP_EXPORT class BootloaderDescView {
public:
    [[nodiscard]] static BootloaderDescView current_compiled() noexcept;

    /// Validates `desc.magic_byte == kBootloaderDescMagicByte` (returns `Error::invalid_arg()` on mismatch).
    [[nodiscard]] static Result<BootloaderDescView>
    from_struct(const esp_bootloader_desc_t &desc) noexcept;

    /// Alignment-safe `memcpy` parser + magic check from raw 80-byte image span.
    [[nodiscard]] static Result<esp_bootloader_desc_t>
    parse_bytes(std::span<const std::byte, sizeof(esp_bootloader_desc_t)> raw) noexcept;

    [[nodiscard]] uint32_t version() const noexcept;
    [[nodiscard]] uint8_t secure_version() const noexcept;
    [[nodiscard]] std::string_view idf_version() const noexcept;
    [[nodiscard]] std::string_view date_time() const noexcept;
    [[nodiscard]] const esp_bootloader_desc_t &raw() const noexcept;

private:
    explicit BootloaderDescView(const esp_bootloader_desc_t &desc) noexcept;

    const esp_bootloader_desc_t *desc_;
};

} // namespace idf_cpp::sys
