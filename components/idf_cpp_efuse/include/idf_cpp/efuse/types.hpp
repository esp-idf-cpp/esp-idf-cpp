#pragma once

/**
 * @file types.hpp
 * @brief SoC-normalized eFuse capability traits, error constants, block/key/purpose enums, and hardware quirk guards.
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <cstddef>
#include <cstdint>
#include <expected>

#include "esp_efuse.h"
#include "esp_efuse_chip.h" // IWYU pragma: keep
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "sdkconfig.h"    // IWYU pragma: keep
#include "soc/soc_caps.h" // IWYU pragma: keep

namespace idf_cpp::efuse {

IDF_CPP_EXPORT inline constexpr std::size_t kKeyBlockCount =
    static_cast<std::size_t>(EFUSE_BLK_KEY_MAX - EFUSE_BLK_KEY0);

#if defined(SOC_EFUSE_KEY_PURPOSE_FIELD) && (SOC_EFUSE_KEY_PURPOSE_FIELD)
IDF_CPP_EXPORT inline constexpr bool kHasKeyPurposeField = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasKeyPurposeField = false;
#endif

#if defined(SOC_SUPPORT_SECURE_BOOT_REVOKE_KEY) && (SOC_SUPPORT_SECURE_BOOT_REVOKE_KEY)
IDF_CPP_EXPORT inline constexpr bool kHasSecureBootRevokeKey = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasSecureBootRevokeKey = false;
#endif

#if defined(SOC_EFUSE_BLOCK9_KEY_PURPOSE_QUIRK) && (SOC_EFUSE_BLOCK9_KEY_PURPOSE_QUIRK)
IDF_CPP_EXPORT inline constexpr bool kHasBlock9KeyPurposeQuirk = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasBlock9KeyPurposeQuirk = false;
#endif

#if defined(SOC_SUPPORTS_SECURE_DL_MODE) && (SOC_SUPPORTS_SECURE_DL_MODE)
IDF_CPP_EXPORT inline constexpr bool kHasSecureDlMode = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasSecureDlMode = false;
#endif

#if (defined(CONFIG_ESP32_REV_MIN_FULL) && (CONFIG_ESP32_REV_MIN_FULL >= 300)) || \
    !(defined(CONFIG_IDF_TARGET_ESP32) && (CONFIG_IDF_TARGET_ESP32))
IDF_CPP_EXPORT inline constexpr bool kHasSecureBootKeyDigests = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasSecureBootKeyDigests = false;
#endif

#if defined(SOC_EFUSE_SECURE_BOOT_KEY_DIGESTS)
IDF_CPP_EXPORT inline constexpr std::size_t kSecureBootKeyDigestCount =
    static_cast<std::size_t>(SOC_EFUSE_SECURE_BOOT_KEY_DIGESTS);
#else
IDF_CPP_EXPORT inline constexpr std::size_t kSecureBootKeyDigestCount = 0U;
#endif

IDF_CPP_EXPORT template <typename Tag = void>
concept HasKeyPurposeField = kHasKeyPurposeField;

IDF_CPP_EXPORT template <typename Tag = void>
concept HasSecureBootRevokeKey = kHasSecureBootRevokeKey;

IDF_CPP_EXPORT template <typename Tag = void>
concept HasSecureDlMode = kHasSecureDlMode;

/// eFuse-specific `idf_cpp::Error` constants wrapping `ESP_ERR_EFUSE_*`.
namespace errc {

IDF_CPP_EXPORT inline constexpr Error kCntIsFull{ESP_ERR_EFUSE_CNT_IS_FULL};
IDF_CPP_EXPORT inline constexpr Error kRepeatedProg{ESP_ERR_EFUSE_REPEATED_PROG};
IDF_CPP_EXPORT inline constexpr Error kCoding{ESP_ERR_CODING};
IDF_CPP_EXPORT inline constexpr Error kNotEnoughUnusedKeyBlocks{ESP_ERR_NOT_ENOUGH_UNUSED_KEY_BLOCKS};
IDF_CPP_EXPORT inline constexpr Error kBurnWrDis{ESP_ERR_BURN_WR_DIS};

} // namespace errc

/// Valid eFuse hardware blocks (omits `EFUSE_BLK_MAX`).
IDF_CPP_EXPORT enum class BlockId : uint8_t {
    Block0 = EFUSE_BLK0,
    Block1 = EFUSE_BLK1,
    Block2 = EFUSE_BLK2,
    Block3 = EFUSE_BLK3,
#if !defined(CONFIG_IDF_TARGET_ESP32) || !(CONFIG_IDF_TARGET_ESP32)
    Block4 = EFUSE_BLK4,
    Block5 = EFUSE_BLK5,
    Block6 = EFUSE_BLK6,
    Block7 = EFUSE_BLK7,
    Block8 = EFUSE_BLK8,
    Block9 = EFUSE_BLK9,
    Block10 = EFUSE_BLK10,
#endif
};

[[nodiscard]] IDF_CPP_EXPORT constexpr esp_efuse_block_t to_esp(BlockId blk) noexcept {
    return static_cast<esp_efuse_block_t>(blk);
}

/// Logical eFuse key slots (`Key0..Key2` on `S0`, `Key0..Key5` on `S1`).
IDF_CPP_EXPORT enum class KeyBlock : uint8_t {
    Key0 = 0,
    Key1 = 1,
    Key2 = 2,
#if defined(SOC_EFUSE_KEY_PURPOSE_FIELD) && (SOC_EFUSE_KEY_PURPOSE_FIELD)
    Key3 = 3,
    Key4 = 4,
    Key5 = 5,
#endif
};

[[nodiscard]] IDF_CPP_EXPORT constexpr bool is_valid(KeyBlock key) noexcept {
    return static_cast<std::size_t>(key) < kKeyBlockCount;
}

[[nodiscard]] IDF_CPP_EXPORT constexpr Result<esp_efuse_block_t> to_esp_block(KeyBlock key) noexcept {
    if (!is_valid(key)) {
        return std::unexpected(Error::invalid_arg());
    }
    return static_cast<esp_efuse_block_t>(static_cast<std::size_t>(EFUSE_BLK_KEY0) +
                                          static_cast<std::size_t>(key));
}

/// Block coding scheme across `S0` (`None`/`ThreeFour`/`Repeat`) and `S1` (`None`/`ReedSolomon`).
IDF_CPP_EXPORT enum class CodingScheme : uint8_t {
    None = 0,
    ThreeFour = 1,
    Repeat = 2,
    ReedSolomon = 3,
};

static_assert(static_cast<int>(CodingScheme::None) == static_cast<int>(EFUSE_CODING_SCHEME_NONE),
              "CodingScheme::None mismatch");
#if defined(CONFIG_IDF_TARGET_ESP32) && (CONFIG_IDF_TARGET_ESP32)
static_assert(static_cast<int>(CodingScheme::ThreeFour) == static_cast<int>(EFUSE_CODING_SCHEME_3_4),
              "CodingScheme::ThreeFour mismatch");
static_assert(static_cast<int>(CodingScheme::Repeat) == static_cast<int>(EFUSE_CODING_SCHEME_REPEAT),
              "CodingScheme::Repeat mismatch");
#else
static_assert(static_cast<int>(CodingScheme::ReedSolomon) == static_cast<int>(EFUSE_CODING_SCHEME_RS),
              "CodingScheme::ReedSolomon mismatch");
#endif

/// Key block purpose (`S0` fixed per block vs `S1` programmable; omits `ESP_EFUSE_KEY_PURPOSE_MAX`).
IDF_CPP_EXPORT enum class KeyPurpose : uint8_t {
    User = ESP_EFUSE_KEY_PURPOSE_USER,
#if defined(SOC_EFUSE_KEY_PURPOSE_FIELD) && (SOC_EFUSE_KEY_PURPOSE_FIELD)
    Reserved = ESP_EFUSE_KEY_PURPOSE_RESERVED,
    XtsAes256Key1 = ESP_EFUSE_KEY_PURPOSE_XTS_AES_256_KEY_1,
    XtsAes256Key2 = ESP_EFUSE_KEY_PURPOSE_XTS_AES_256_KEY_2,
    XtsAes128Key = ESP_EFUSE_KEY_PURPOSE_XTS_AES_128_KEY,
    HmacDownAll = ESP_EFUSE_KEY_PURPOSE_HMAC_DOWN_ALL,
    HmacDownJtag = ESP_EFUSE_KEY_PURPOSE_HMAC_DOWN_JTAG,
    HmacDownDigitalSignature = ESP_EFUSE_KEY_PURPOSE_HMAC_DOWN_DIGITAL_SIGNATURE,
    HmacUp = ESP_EFUSE_KEY_PURPOSE_HMAC_UP,
    SecureBootDigest0 = ESP_EFUSE_KEY_PURPOSE_SECURE_BOOT_DIGEST0,
    SecureBootDigest1 = ESP_EFUSE_KEY_PURPOSE_SECURE_BOOT_DIGEST1,
    SecureBootDigest2 = ESP_EFUSE_KEY_PURPOSE_SECURE_BOOT_DIGEST2,
#else
    System = ESP_EFUSE_KEY_PURPOSE_SYSTEM,
    FlashEncryption = ESP_EFUSE_KEY_PURPOSE_FLASH_ENCRYPTION,
    SecureBootV2 = ESP_EFUSE_KEY_PURPOSE_SECURE_BOOT_V2,
#endif
};

/**
 * @brief Validates hardware block-to-purpose compatibility before burning.
 *
 * Enforces fixed slot assignments on `esp32` (`S0`) and rejects XTS-AES Flash/PSRAM
 * encryption keys on `KeyBlock::Key5` (`BLK9`) when `kHasBlock9KeyPurposeQuirk` (`esp32s3` errata).
 */
[[nodiscard]] IDF_CPP_EXPORT constexpr bool is_purpose_allowed_on_block(KeyBlock key,
                                                                      KeyPurpose purpose) noexcept {
    if (!is_valid(key)) {
        return false;
    }
#if defined(SOC_EFUSE_KEY_PURPOSE_FIELD) && (SOC_EFUSE_KEY_PURPOSE_FIELD)
    if (purpose == KeyPurpose::Reserved) {
        return false;
    }
#if defined(SOC_EFUSE_BLOCK9_KEY_PURPOSE_QUIRK) && (SOC_EFUSE_BLOCK9_KEY_PURPOSE_QUIRK)
    if (key == KeyBlock::Key5 &&
        (purpose == KeyPurpose::XtsAes256Key1 || purpose == KeyPurpose::XtsAes256Key2 ||
         purpose == KeyPurpose::XtsAes128Key)) {
        return false;
    }
#endif
    switch (purpose) {
    case KeyPurpose::User:
    case KeyPurpose::XtsAes256Key1:
    case KeyPurpose::XtsAes256Key2:
    case KeyPurpose::XtsAes128Key:
    case KeyPurpose::HmacDownAll:
    case KeyPurpose::HmacDownJtag:
    case KeyPurpose::HmacDownDigitalSignature:
    case KeyPurpose::HmacUp:
    case KeyPurpose::SecureBootDigest0:
    case KeyPurpose::SecureBootDigest1:
    case KeyPurpose::SecureBootDigest2:
        return true;
    case KeyPurpose::Reserved:
        return false;
    }
    return false;
#else
    switch (key) {
    case KeyBlock::Key0:
        return purpose == KeyPurpose::FlashEncryption || purpose == KeyPurpose::User;
    case KeyBlock::Key1:
        return purpose == KeyPurpose::SecureBootV2 || purpose == KeyPurpose::User;
    case KeyBlock::Key2:
        return purpose == KeyPurpose::User;
    }
    return false;
#endif
}

IDF_CPP_EXPORT enum class RomLogScheme : uint8_t {
    AlwaysOn = ESP_EFUSE_ROM_LOG_ALWAYS_ON,
    OnGpioLow = ESP_EFUSE_ROM_LOG_ON_GPIO_LOW,
    OnGpioHigh = ESP_EFUSE_ROM_LOG_ON_GPIO_HIGH,
    AlwaysOff = ESP_EFUSE_ROM_LOG_ALWAYS_OFF,
};

IDF_CPP_EXPORT enum class DigestSlot : uint8_t {
    Slot0 = 0,
    Slot1 = 1,
    Slot2 = 2,
};

} // namespace idf_cpp::efuse
