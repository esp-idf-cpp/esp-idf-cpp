#pragma once

/**
 * @file efuse.hpp
 * @brief Umbrella public header for `idf_cpp_efuse`, non-nestable `BatchBurnGuard`, block/register/key operations, and chip security fuses.
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "esp_efuse.h"
#include "esp_efuse_chip.h"         // IWYU pragma: keep
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/efuse/field.hpp"         // IWYU pragma: export
#include "idf_cpp/efuse/hal_and_calib.hpp" // IWYU pragma: export
#include "idf_cpp/efuse/table.hpp"         // IWYU pragma: export
#include "idf_cpp/efuse/types.hpp"         // IWYU pragma: export
#include "sdkconfig.h"                 // IWYU pragma: keep
#include "soc/soc_caps.h"              // IWYU pragma: keep

namespace idf_cpp::efuse {

/**
 * @brief Move-only, strictly non-nestable RAII guard for batch eFuse programming (`ARB-006`).
 *
 * Contracts:
 * - **Non-nestable:** Calling `begin()` while a batch is already active returns
 *   `Error::invalid_state()` (prevents ESP-IDF's recursive `_lock_t` leak on cancel/commit).
 * - **Same-task affinity:** `commit()`, `cancel()`, and `~BatchBurnGuard()` MUST run on
 *   the same task that called `begin()`.
 * - **Read isolation:** Reads during an active batch return committed values, NOT staged writes.
 * - **Mutual exclusion:** Never call `write_key()`, `write_keys()`, or `destroy_key_block()`
 *   while a `BatchBurnGuard` is active.
 * - Destructor automatically cancels staged writes if still active.
 */
IDF_CPP_EXPORT class [[nodiscard]] BatchBurnGuard {
public:
    BatchBurnGuard() noexcept = default;
    BatchBurnGuard(const BatchBurnGuard &) = delete("BatchBurnGuard owns an exclusive eFuse batch");
    BatchBurnGuard &operator=(const BatchBurnGuard &) =
        delete("BatchBurnGuard owns an exclusive eFuse batch");

    BatchBurnGuard(BatchBurnGuard &&other) noexcept;
    BatchBurnGuard &operator=(BatchBurnGuard &&other) noexcept;
    ~BatchBurnGuard() noexcept;

    [[nodiscard]] static Result<BatchBurnGuard> begin() noexcept;

    [[nodiscard]] Status commit() noexcept;
    [[nodiscard]] Status cancel() noexcept;
    [[nodiscard]] bool is_active() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    explicit BatchBurnGuard(bool active) noexcept;

    bool active_{false};
};

// ---------------------------------------------------------------------------
// Block & Register Operations (Zero `assert()` Traps)
// ---------------------------------------------------------------------------

/**
 * @brief Reads a 32-bit eFuse register via `esp_efuse_read_block()` (`ARB-002`).
 *
 * Rejects `BlockId::Block0` and out-of-range register indices (including coding-scheme
 * boundaries: 6 regs for `ThreeFour`, 4 regs for `Repeat`) with `Error::invalid_arg()`
 * or `errc::kCoding`, rather than calling `esp_efuse_read_reg()` which aborts via `assert()`.
 */
IDF_CPP_EXPORT [[nodiscard]] Result<uint32_t> read_reg(BlockId block, unsigned reg_idx) noexcept;

/// Validates `reg_idx` against block bounds before calling `esp_efuse_write_reg()`.
IDF_CPP_EXPORT [[nodiscard]] Status write_reg(BlockId block, unsigned reg_idx, uint32_t value) noexcept;

IDF_CPP_EXPORT [[nodiscard]] Status read_block(BlockId block, std::span<std::byte> dst,
                                           std::size_t bit_offset, std::size_t bit_count) noexcept;

IDF_CPP_EXPORT [[nodiscard]] Status write_block(BlockId block, std::span<const std::byte> src,
                                            std::size_t bit_offset, std::size_t bit_count) noexcept;

IDF_CPP_EXPORT [[nodiscard]] Result<bool> is_block_empty(BlockId block) noexcept;
IDF_CPP_EXPORT [[nodiscard]] CodingScheme coding_scheme(BlockId block) noexcept;

/// Permanent write protection (`Block0` not supported -> `Error::not_supported()` / `Error::invalid_arg()`).
IDF_CPP_EXPORT [[nodiscard]] Status set_write_protect(BlockId block) noexcept;

/// Permanent read protection (`Block0` not supported -> `Error::not_supported()` / `Error::invalid_arg()`).
IDF_CPP_EXPORT [[nodiscard]] Status set_read_protect(BlockId block) noexcept;

/// Clears uncommitted eFuse write registers. @warning NOT thread-safe; serialize or hold `BatchBurnGuard`.
IDF_CPP_EXPORT void reset_staged_writes() noexcept;

// ---------------------------------------------------------------------------
// Key Block Operations (All `KeyBlock` Inputs Bounds-Checked)
// ---------------------------------------------------------------------------

IDF_CPP_EXPORT [[nodiscard]] Result<bool> get_key_dis_read(KeyBlock key) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Status set_key_dis_read(KeyBlock key) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Result<bool> get_key_dis_write(KeyBlock key) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Status set_key_dis_write(KeyBlock key) noexcept;

/// Always returns `true` on `esp32` (`S0`), which lacks programmable key-purpose fields.
IDF_CPP_EXPORT [[nodiscard]] Result<bool> get_keypurpose_dis_write(KeyBlock key) noexcept;

IDF_CPP_EXPORT [[nodiscard]] Result<bool> is_key_block_unused(KeyBlock key) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Result<KeyPurpose> get_key_purpose(KeyBlock key) noexcept;
IDF_CPP_EXPORT [[nodiscard]] std::optional<KeyBlock> find_purpose(KeyPurpose purpose) noexcept;

/**
 * @brief Programs `key_bytes` into `key` with `purpose` and burns protection bits atomically.
 *
 * Contracts:
 * - Validates `is_purpose_allowed_on_block(key, purpose)` (`Error::invalid_arg()` / `Error::not_supported()`).
 * - Automatically sets read protection for hardware-only purposes (XTS-AES, HMAC, DS).
 * - Manages batch burn internally; NEVER call inside an active `BatchBurnGuard`.
 */
IDF_CPP_EXPORT [[nodiscard]] Status write_key(KeyBlock key, KeyPurpose purpose,
                                          std::span<const uint8_t> key_bytes) noexcept;

/**
 * @brief Programs multiple 256-bit keys into unused key blocks atomically.
 *
 * Contracts:
 * - Requires `purposes.size() == keys.size()` and `1 <= keys.size() <= kKeyBlockCount`.
 * - Returns `errc::kNotEnoughUnusedKeyBlocks` if insufficient unused blocks remain.
 * - Manages batch burn internally; NEVER call inside an active `BatchBurnGuard`.
 */
IDF_CPP_EXPORT [[nodiscard]] Status
write_keys(std::span<const KeyPurpose> purposes,
           std::span<const std::array<uint8_t, 32>> keys) noexcept;

/**
 * @brief Irreversibly destroys data in `key` (burns unset bits if writable, then sets read protection).
 *
 * Returns `Error::fail()` if block is write-protected and read protection cannot be burned.
 * NEVER call inside an active `BatchBurnGuard`.
 */
IDF_CPP_EXPORT [[nodiscard]] Status destroy_key_block(KeyBlock key) noexcept;

// ---------------------------------------------------------------------------
// S1 Programmable Key-Purpose & Secure Boot Revocation APIs
// ---------------------------------------------------------------------------

#if defined(SOC_EFUSE_KEY_PURPOSE_FIELD) && (SOC_EFUSE_KEY_PURPOSE_FIELD)
IDF_CPP_EXPORT [[nodiscard]] Result<FieldDesc> purpose_field(KeyBlock key) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Result<FieldDesc> key_field(KeyBlock key) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Status set_key_purpose(KeyBlock key, KeyPurpose purpose) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Status set_keypurpose_dis_write(KeyBlock key) noexcept;
IDF_CPP_EXPORT [[nodiscard]] std::optional<KeyBlock> find_unused_key_block() noexcept;
IDF_CPP_EXPORT [[nodiscard]] std::size_t count_unused_key_blocks() noexcept;
#endif

#if defined(SOC_SUPPORT_SECURE_BOOT_REVOKE_KEY) && (SOC_SUPPORT_SECURE_BOOT_REVOKE_KEY)
IDF_CPP_EXPORT [[nodiscard]] bool is_digest_revoked(DigestSlot slot) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Status revoke_digest(DigestSlot slot) noexcept;
IDF_CPP_EXPORT [[nodiscard]] bool is_digest_revoke_write_protected(DigestSlot slot) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Status write_protect_digest_revoke(DigestSlot slot) noexcept;
#endif

#if (defined(CONFIG_ESP32_REV_MIN_FULL) && (CONFIG_ESP32_REV_MIN_FULL >= 300)) || \
    !(defined(CONFIG_IDF_TARGET_ESP32) && (CONFIG_IDF_TARGET_ESP32))
IDF_CPP_EXPORT struct SecureBootKeyDigests {
    std::array<const void *, kSecureBootKeyDigestCount> digests{};
};

IDF_CPP_EXPORT [[nodiscard]] Result<SecureBootKeyDigests> read_secure_boot_key_digests() noexcept;
#endif

// ---------------------------------------------------------------------------
// Chip Package, Anti-Rollback & ROM Security Fuses
// ---------------------------------------------------------------------------

IDF_CPP_EXPORT [[nodiscard]] uint32_t package_version() noexcept;
IDF_CPP_EXPORT [[nodiscard]] uint32_t read_secure_version() noexcept;
IDF_CPP_EXPORT [[nodiscard]] bool check_secure_version(uint32_t app_secure_version) noexcept;

/// Requires `CodingScheme::None`; returns `Error::not_supported()` on `ThreeFour` / `Repeat`.
IDF_CPP_EXPORT [[nodiscard]] Status update_secure_version(uint32_t app_secure_version) noexcept;

/**
 * @brief Returns true if Flash Encryption is enabled according to eFuse manager state.
 *
 * @warning NOT IRAM-safe when `CONFIG_EFUSE_VIRTUAL_KEEP_IN_FLASH` is enabled; use
 *          `idf_cpp::efuse::hal::is_flash_encryption_enabled()` for IRAM/cache-disabled checks.
 */
IDF_CPP_EXPORT [[nodiscard]] bool is_flash_encryption_enabled() noexcept;

/// Permanently disables ROM download mode (`Error::not_supported()` on ESP32 silicon rev < 3.0).
IDF_CPP_EXPORT [[nodiscard]] Status disable_rom_download_mode() noexcept;

/// One-time write from default (`Error::invalid_state()` if already changed or write-protected).
IDF_CPP_EXPORT [[nodiscard]] Status set_rom_log_scheme(RomLogScheme scheme) noexcept;

/// Checks `BLOCK0` consistency errors if `EFUSE_ERR_RST_ENABLE` is active (`Error::fail()` requires reboot).
IDF_CPP_EXPORT [[nodiscard]] Status check_block0_errors() noexcept;

#if defined(CONFIG_IDF_TARGET_ESP32) && (CONFIG_IDF_TARGET_ESP32)
/// Permanently disables fallback BASIC ROM console on classic ESP32 (`S0`).
IDF_CPP_EXPORT void disable_basic_rom_console() noexcept;
#endif

#if defined(SOC_SUPPORTS_SECURE_DL_MODE) && (SOC_SUPPORTS_SECURE_DL_MODE)
/// Permanently restricts ROM download mode to Secure Download mode (`S1`).
IDF_CPP_EXPORT [[nodiscard]] Status enable_rom_secure_download_mode() noexcept;
#endif

#if defined(CONFIG_EFUSE_VIRTUAL_KEEP_IN_FLASH) && (CONFIG_EFUSE_VIRTUAL_KEEP_IN_FLASH)
IDF_CPP_EXPORT void init_virtual_mode_in_flash(uint32_t offset, uint32_t size) noexcept;
#endif

} // namespace idf_cpp::efuse
