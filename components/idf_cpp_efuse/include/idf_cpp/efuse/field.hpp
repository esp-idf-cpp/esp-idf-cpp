#pragma once

/**
 * @file field.hpp
 * @brief Non-null eFuse field descriptor wrapper with bounds-checked bit/blob/count read/write APIs.
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <cstddef>
#include <expected>
#include <span>
#include <type_traits>

#include "esp_efuse.h"
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"

namespace idf_cpp::efuse {

/**
 * @brief Non-null, trivially copyable descriptor wrapping a static `esp_efuse_desc_t*[]` table.
 *
 * Contracts:
 * - `from_c_table()` rejects `table == nullptr`, `table[0] == nullptr`, or zero bit width
 *   with `Error::invalid_arg()` (preventing `esp_efuse_write_field_bit()` null-deref traps).
 * - `read_bit()` routes via `read_blob()` (never `esp_efuse_read_field_bit()` `assert()` traps).
 * - All reads return committed hardware/virtual values (uncommitted `BatchBurnGuard` writes are hidden).
 * - Under `3/4` or `ReedSolomon` coding schemes, writing multiple fields in the same coding unit
 *   or block requires an active `BatchBurnGuard`.
 */
IDF_CPP_EXPORT class FieldDesc {
public:
    FieldDesc() = delete("use FieldDesc::from_c_table() or idf_cpp::efuse::fields::*()");
    FieldDesc(std::nullptr_t) = delete("FieldDesc cannot be null");

    [[nodiscard]] static Result<FieldDesc>
    from_c_table(const esp_efuse_desc_t *const *table) noexcept;

    [[nodiscard]] std::size_t bit_size() const noexcept;

    /// Requires `bit_size() == 1`; returns `Error::invalid_arg()` otherwise.
    [[nodiscard]] Result<bool> read_bit() const noexcept;

    /// `dst_bits == 0` reads full `bit_size()`; returns `Error::invalid_size()` if `dst` is too small.
    [[nodiscard]] Status read_blob(std::span<std::byte> dst,
                                   std::size_t dst_bits = 0U) const noexcept;

    [[nodiscard]] Result<std::size_t> read_set_bit_count() const noexcept;

    /// Irreversible on real hardware; returns `Error::invalid_size()` if `src` has fewer than `src_bits` bits.
    [[nodiscard]] Status write_blob(std::span<const std::byte> src,
                                    std::size_t src_bits) const noexcept;

    /// Irreversible; returns `errc::kCntIsFull` if fewer than `count` zero bits remain.
    [[nodiscard]] Status write_cnt(std::size_t count) const noexcept;

    /// Requires `bit_size() == 1`; idempotent (`Ok`) if bit is already programmed to 1.
    [[nodiscard]] Status write_bit() const noexcept;

    [[nodiscard]] const esp_efuse_desc_t *const *raw() const noexcept;

    template <typename T>
        requires(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>)
    [[nodiscard]] Result<T> read_value() const noexcept {
        const std::size_t bits = bit_size();
        if (bits == 0U || bits > (sizeof(T) * 8U)) {
            return std::unexpected(Error::invalid_size());
        }
        std::remove_cv_t<T> out{};
        IDF_CPP_RETURN_IF_ERROR(
            read_blob(std::as_writable_bytes(std::span<std::remove_cv_t<T>, 1>{&out, 1}), bits));
        return out;
    }

private:
    explicit FieldDesc(const esp_efuse_desc_t *const *table) noexcept;

    const esp_efuse_desc_t *const *table_;
};

} // namespace idf_cpp::efuse
