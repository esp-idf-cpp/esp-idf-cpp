#pragma once

/**
 * @file hal_and_calib.hpp
 * @brief Raw eFuse HAL getters and bounds-checked S2/S3 RTC ADC calibration wrappers.
 *
 * Intentionally excludes unguarded `esp32s3/esp_efuse_rtc_calib.h` from public headers (`ARB-003`).
 * Full chip info (`esp_chip_info.h`) and derived interface MACs (`esp_mac.h`) live in `C04` (`idf_cpp_pm`).
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <cstdint>

#include "hal/efuse_hal.h" // IWYU pragma: keep
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/string_and_bytes.hpp"
#include "sdkconfig.h" // IWYU pragma: keep

#if defined(CONFIG_IDF_TARGET_ESP32S2) && (CONFIG_IDF_TARGET_ESP32S2)
#include "esp_efuse_rtc_table.h"
#endif

namespace idf_cpp::efuse {

IDF_CPP_EXPORT enum class AdcUnit : uint8_t {
    Unit1 = 0,
    Unit2 = 1,
};

IDF_CPP_EXPORT enum class AdcAtten : uint8_t {
    Db0 = 0,
    Db2_5 = 1, // NOLINT(readability-identifier-naming)
    Db6 = 2,
    Db12 = 3,
};

/**
 * @brief Low-level eFuse HAL register readers (`hal/efuse_hal.h`).
 *
 * All functions read hardware eFuse registers directly and are IRAM-safe (`0` Flash cache reads).
 */
namespace hal {

/// Reads the 6-byte factory base MAC into an `alignas(4)` buffer before constructing `MacAddress` (`ARB-011`).
IDF_CPP_EXPORT [[nodiscard]] MacAddress get_factory_mac() noexcept;

/// Returns silicon revision encoded as `major * 100 + minor`.
IDF_CPP_EXPORT [[nodiscard]] uint32_t chip_revision() noexcept;

IDF_CPP_EXPORT [[nodiscard]] uint32_t major_chip_version() noexcept;
IDF_CPP_EXPORT [[nodiscard]] uint32_t minor_chip_version() noexcept;

/// Returns eFuse block revision encoded as `major * 100 + minor`.
IDF_CPP_EXPORT [[nodiscard]] uint32_t block_version() noexcept;

IDF_CPP_EXPORT [[nodiscard]] uint32_t chip_package_version() noexcept;

/// Reads hardware `FLASH_CRYPT_CNT` / `SPI_BOOT_CRYPT_CNT` odd-parity directly (IRAM-safe).
IDF_CPP_EXPORT [[nodiscard]] bool is_flash_encryption_enabled() noexcept;

IDF_CPP_EXPORT [[nodiscard]] bool disable_wafer_version_major() noexcept;
IDF_CPP_EXPORT [[nodiscard]] bool disable_blk_version_major() noexcept;

} // namespace hal

#if defined(CONFIG_IDF_TARGET_ESP32S2) && (CONFIG_IDF_TARGET_ESP32S2)

/**
 * @brief Bounds-checked ESP32-S2 RTC ADC/temperature eFuse calibration readers (zero `assert()` traps).
 */
namespace s2_rtc_calib {

IDF_CPP_EXPORT inline constexpr int kAdcCalibVersion = ESP_EFUSE_ADC_CALIB_VER;
IDF_CPP_EXPORT inline constexpr uint8_t kMinTag = RTCCALIB_V1IDX_A10L;
IDF_CPP_EXPORT inline constexpr uint8_t kMaxTag = RTCCALIB_IDX_TMPSENSOR;

IDF_CPP_EXPORT [[nodiscard]] int read_calib_version() noexcept;

/// Validates `version` (`1..2`), `unit`, `atten`, and `extra_params` (`0..1`) before computing tag.
IDF_CPP_EXPORT [[nodiscard]] Result<uint8_t> get_tag(int version, AdcUnit unit, AdcAtten atten,
                                                 int extra_params) noexcept;

/// Validates `tag` in `[1, 33]`, returning `Error::invalid_arg()` on out-of-range tags.
IDF_CPP_EXPORT [[nodiscard]] Result<int> read_raw_value(uint8_t tag) noexcept;

/// Validates `tag` in `[1, 33]`; when `skip_efuse_reading` is true, resolves using zeroed inputs.
IDF_CPP_EXPORT [[nodiscard]] Result<int> read_parsed_value(uint8_t tag,
                                                       bool skip_efuse_reading = false) noexcept;

} // namespace s2_rtc_calib

#endif // CONFIG_IDF_TARGET_ESP32S2

#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)

/**
 * @brief Bounds-checked ESP32-S3 RTC ADC eFuse calibration readers (isolates unguarded `esp_efuse_rtc_calib.h`).
 */
namespace s3_rtc_calib {

IDF_CPP_EXPORT inline constexpr int kAdcCalibVersion = 1;

IDF_CPP_EXPORT struct CalibVoltage {
    uint32_t digital_code{0U};
    uint32_t voltage_mv{0U};
};

IDF_CPP_EXPORT [[nodiscard]] int version() noexcept;

/// Validates `version`, `unit`, and `atten` before querying eFuse (returns `Error::invalid_arg()` instead of asserting).
IDF_CPP_EXPORT [[nodiscard]] Result<uint32_t> init_code(int version, AdcUnit unit,
                                                    AdcAtten atten) noexcept;

IDF_CPP_EXPORT [[nodiscard]] Result<CalibVoltage> cal_voltage(int version, AdcUnit unit,
                                                          AdcAtten atten) noexcept;

} // namespace s3_rtc_calib

#endif // CONFIG_IDF_TARGET_ESP32S3

} // namespace idf_cpp::efuse
