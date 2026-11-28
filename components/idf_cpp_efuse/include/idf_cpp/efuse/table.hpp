#pragma once

/**
 * @file table.hpp
 * @brief Module-safe out-of-line accessors isolating unguarded `esp_efuse_table.h` (`ARB-003`).
 *
 * Public consumers MUST NOT include `esp_efuse_table.h`; common and target-specific built-in
 * fields are exposed here as typed `FieldDesc` getters, while user CSV tables construct
 * `FieldDesc::from_c_table()` directly.
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include "idf_cpp/core/export.hpp"
#include "idf_cpp/efuse/field.hpp"
#include "sdkconfig.h" // IWYU pragma: keep

namespace idf_cpp::efuse::fields {

// ---------------------------------------------------------------------------
// Common Fields Across ESP32 (S0), ESP32-S2 (S1), and ESP32-S3 (S1)
// ---------------------------------------------------------------------------
IDF_CPP_EXPORT [[nodiscard]] FieldDesc mac() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc custom_mac() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc secure_version() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc wr_dis() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc rd_dis() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc wr_dis_rd_dis() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc wr_dis_mac() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc wr_dis_custom_mac() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc wr_dis_secure_version() noexcept;

// ---------------------------------------------------------------------------
// Classic ESP32 (S0) Fields
// ---------------------------------------------------------------------------
#if defined(CONFIG_IDF_TARGET_ESP32) && (CONFIG_IDF_TARGET_ESP32)
IDF_CPP_EXPORT [[nodiscard]] FieldDesc uart_download_dis() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc flash_crypt_cnt() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc flash_crypt_config() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc coding_scheme() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc disable_app_cpu() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc disable_bt() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_cache() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc jtag_disable() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc console_debug_disable() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc abs_done_0() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc abs_done_1() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc mac_crc() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc custom_mac_crc() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc mac_version() noexcept;
#endif

// ---------------------------------------------------------------------------
// S1 Common Fields (ESP32-S2 and ESP32-S3)
// ---------------------------------------------------------------------------
#if (defined(CONFIG_IDF_TARGET_ESP32S2) && (CONFIG_IDF_TARGET_ESP32S2)) || \
    (defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3))
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_download_mode() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc spi_boot_crypt_cnt() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc secure_boot_en() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc secure_boot_aggressive_revoke() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc enable_security_download() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_icache() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_dcache() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_download_icache() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_download_dcache() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc soft_dis_jtag() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc hard_dis_jtag() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc user_data() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc sys_data_part2() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc optional_unique_id() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc wafer_version_major() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc wafer_version_minor_lo() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc wafer_version_minor_hi() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc pkg_version() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc blk_version_major() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc blk_version_minor() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc uart_print_control() noexcept;
#endif

// ---------------------------------------------------------------------------
// ESP32-S2 (S1) Specific Fields
// ---------------------------------------------------------------------------
#if defined(CONFIG_IDF_TARGET_ESP32S2) && (CONFIG_IDF_TARGET_ESP32S2)
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_usb() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_legacy_spi_boot() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_usb_download_mode() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc uart_print_channel() noexcept;
#endif

// ---------------------------------------------------------------------------
// ESP32-S3 (S1) Specific Fields
// ---------------------------------------------------------------------------
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_app_cpu() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_usb_otg() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_usb_jtag() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_usb_serial_jtag() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_direct_boot() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_usb_otg_download_mode() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_usb_serial_jtag_download_mode() noexcept;
IDF_CPP_EXPORT [[nodiscard]] FieldDesc dis_usb_serial_jtag_rom_print() noexcept;
#endif

} // namespace idf_cpp::efuse::fields
