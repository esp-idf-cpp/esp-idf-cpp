#pragma once

/**
 * @file clk_tree_defs.hpp
 * @brief Normalized `S0`/`S1` clock tree definitions, approximate RC/XTAL frequencies, and capability-gated peripheral clock sources.
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <cstdint>

#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/traits_and_units.hpp"
#include "sdkconfig.h" // IWYU pragma: keep
#include "soc/clk_tree_defs.h"
#include "soc/soc_caps.h" // IWYU pragma: keep

namespace idf_cpp::sys {

IDF_CPP_EXPORT inline constexpr Hz kRcFastApproxFreq{SOC_CLK_RC_FAST_FREQ_APPROX};
IDF_CPP_EXPORT inline constexpr Hz kRcSlowApproxFreq{SOC_CLK_RC_SLOW_FREQ_APPROX};
IDF_CPP_EXPORT inline constexpr Hz kRcFastD256ApproxFreq{SOC_CLK_RC_FAST_D256_FREQ_APPROX};
IDF_CPP_EXPORT inline constexpr Hz kXtal32kApproxFreq{SOC_CLK_XTAL32K_FREQ_APPROX};

IDF_CPP_EXPORT enum class RootClock : uint8_t {
    IntRcFast = SOC_ROOT_CLK_INT_RC_FAST,
    IntRcSlow = SOC_ROOT_CLK_INT_RC_SLOW,
    ExtXtal = SOC_ROOT_CLK_EXT_XTAL,
    ExtXtal32k = SOC_ROOT_CLK_EXT_XTAL32K,
};

IDF_CPP_EXPORT enum class RootClockCircuit : uint8_t {
    Bbpll = SOC_ROOT_CIRCUIT_CLK_BBPLL,
#if defined(SOC_CLK_APLL_SUPPORTED) && (SOC_CLK_APLL_SUPPORTED)
    Apll = SOC_ROOT_CIRCUIT_CLK_APLL,
#endif
};

IDF_CPP_EXPORT enum class CpuClockSource : uint8_t {
    Xtal = SOC_CPU_CLK_SRC_XTAL,
    Pll = SOC_CPU_CLK_SRC_PLL,
    RcFast = SOC_CPU_CLK_SRC_RC_FAST,
#if defined(SOC_CLK_APLL_SUPPORTED) && (SOC_CLK_APLL_SUPPORTED)
    Apll = SOC_CPU_CLK_SRC_APLL,
#endif
};

IDF_CPP_EXPORT enum class RtcSlowClockSource : uint8_t {
    RcSlow = SOC_RTC_SLOW_CLK_SRC_RC_SLOW,
    Xtal32k = SOC_RTC_SLOW_CLK_SRC_XTAL32K,
    RcFastD256 = SOC_RTC_SLOW_CLK_SRC_RC_FAST_D256,
    Default = SOC_RTC_SLOW_CLK_SRC_DEFAULT,
};

/// Omits deprecated `SOC_RTC_FAST_CLK_SRC_XTAL_DIV`.
IDF_CPP_EXPORT enum class RtcFastClockSource : uint8_t {
#if defined(SOC_CLK_LP_FAST_SUPPORT_XTAL_D4) && (SOC_CLK_LP_FAST_SUPPORT_XTAL_D4)
    XtalD4 = SOC_RTC_FAST_CLK_SRC_XTAL_D4,
#endif
#if defined(SOC_CLK_LP_FAST_SUPPORT_XTAL_D2) && (SOC_CLK_LP_FAST_SUPPORT_XTAL_D2)
    XtalD2 = SOC_RTC_FAST_CLK_SRC_XTAL_D2,
#endif
    RcFast = SOC_RTC_FAST_CLK_SRC_RC_FAST,
    Default = SOC_RTC_FAST_CLK_SRC_DEFAULT,
};

/// Target-independent normalized module clock identifiers (mapped per chip via `to_soc()`).
IDF_CPP_EXPORT enum class ModuleClock : uint8_t {
    Cpu,
    RtcFast,
    RtcSlow,
    Apb,
    PllD2,
    PllF80M,
    PllF160M,
    Xtal32k,
    RcFast,
    RcFastD256,
    Xtal,
    RefTick,
    Apll,
    TempSensor,
};

[[nodiscard]] IDF_CPP_EXPORT constexpr bool is_supported(ModuleClock clk) noexcept {
    switch (clk) {
    case ModuleClock::Cpu:
    case ModuleClock::RtcFast:
    case ModuleClock::RtcSlow:
    case ModuleClock::Apb:
    case ModuleClock::PllF160M:
    case ModuleClock::Xtal32k:
    case ModuleClock::RcFast:
    case ModuleClock::RcFastD256:
    case ModuleClock::Xtal:
        return true;
    case ModuleClock::PllD2:
#if defined(CONFIG_IDF_TARGET_ESP32S2) && (CONFIG_IDF_TARGET_ESP32S2)
        return false;
#else
        return true;
#endif
    case ModuleClock::PllF80M:
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
        return true;
#else
        return false;
#endif
    case ModuleClock::RefTick:
    case ModuleClock::Apll:
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
        return false;
#else
        return true;
#endif
    case ModuleClock::TempSensor:
#if defined(CONFIG_IDF_TARGET_ESP32) && (CONFIG_IDF_TARGET_ESP32)
        return false;
#else
        return true;
#endif
    }
    return false;
}

[[nodiscard]] IDF_CPP_EXPORT constexpr Result<soc_module_clk_t> to_soc(ModuleClock clk) noexcept {
    switch (clk) {
    case ModuleClock::Cpu:
        return SOC_MOD_CLK_CPU;
    case ModuleClock::RtcFast:
        return SOC_MOD_CLK_RTC_FAST;
    case ModuleClock::RtcSlow:
        return SOC_MOD_CLK_RTC_SLOW;
    case ModuleClock::Apb:
        return SOC_MOD_CLK_APB;
    case ModuleClock::PllF160M:
        return SOC_MOD_CLK_PLL_F160M;
    case ModuleClock::Xtal32k:
        return SOC_MOD_CLK_XTAL32K;
    case ModuleClock::RcFast:
        return SOC_MOD_CLK_RC_FAST;
    case ModuleClock::RcFastD256:
        return SOC_MOD_CLK_RC_FAST_D256;
    case ModuleClock::Xtal:
        return SOC_MOD_CLK_XTAL;
    case ModuleClock::PllD2:
#if !defined(CONFIG_IDF_TARGET_ESP32S2) || !(CONFIG_IDF_TARGET_ESP32S2)
        return SOC_MOD_CLK_PLL_D2;
#else
        return std::unexpected(Error::not_supported());
#endif
    case ModuleClock::PllF80M:
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
        return SOC_MOD_CLK_PLL_F80M;
#else
        return std::unexpected(Error::not_supported());
#endif
    case ModuleClock::RefTick:
#if !defined(CONFIG_IDF_TARGET_ESP32S3) || !(CONFIG_IDF_TARGET_ESP32S3)
        return SOC_MOD_CLK_REF_TICK;
#else
        return std::unexpected(Error::not_supported());
#endif
    case ModuleClock::Apll:
#if !defined(CONFIG_IDF_TARGET_ESP32S3) || !(CONFIG_IDF_TARGET_ESP32S3)
        return SOC_MOD_CLK_APLL;
#else
        return std::unexpected(Error::not_supported());
#endif
    case ModuleClock::TempSensor:
#if !defined(CONFIG_IDF_TARGET_ESP32) || !(CONFIG_IDF_TARGET_ESP32)
        return SOC_MOD_CLK_TEMP_SENSOR;
#else
        return std::unexpected(Error::not_supported());
#endif
    }
    return std::unexpected(Error::not_supported());
}

IDF_CPP_EXPORT enum class XtalFreqMHz : uint8_t {
#if defined(CONFIG_IDF_TARGET_ESP32) && (CONFIG_IDF_TARGET_ESP32)
    Auto = SOC_XTAL_FREQ_AUTO,
    Freq24M = SOC_XTAL_FREQ_24M,
    Freq26M = SOC_XTAL_FREQ_26M,
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
    Freq32M = SOC_XTAL_FREQ_32M,
#endif
    Freq40M = SOC_XTAL_FREQ_40M,
};

/// Normalizes `CLK_CAL_RTC_SLOW` (`0` on `esp32` vs `-1` on `esp32s2`/`esp32s3`).
IDF_CPP_EXPORT enum class ClockCalSource : int8_t {
    RtcSlow = CLK_CAL_RTC_SLOW,
#if !defined(CONFIG_IDF_TARGET_ESP32) || !(CONFIG_IDF_TARGET_ESP32)
    RcSlow = CLK_CAL_RC_SLOW,
#endif
    RcFastD256 = CLK_CAL_RC_FAST_D256,
    Xtal32k = CLK_CAL_32K_XTAL,
};

IDF_CPP_EXPORT enum class ClockOutSignal : uint8_t {
#if defined(CONFIG_IDF_TARGET_ESP32) && (CONFIG_IDF_TARGET_ESP32)
    I2s0 = CLKOUT_SIG_I2S0,
    I2s1 = CLKOUT_SIG_I2S1,
#endif
    Pll = CLKOUT_SIG_PLL,
    RcSlow = CLKOUT_SIG_RC_SLOW,
    Xtal = CLKOUT_SIG_XTAL,
#if !defined(CONFIG_IDF_TARGET_ESP32S3) || !(CONFIG_IDF_TARGET_ESP32S3)
    Apll = CLKOUT_SIG_APLL,
    RefTick = CLKOUT_SIG_REF_TICK,
#endif
    PllF80M = CLKOUT_SIG_PLL_F80M,
    RcFast = CLKOUT_SIG_RC_FAST,
};

#if defined(SOC_SYSTIMER_SUPPORTED) && (SOC_SYSTIMER_SUPPORTED)
IDF_CPP_EXPORT enum class SystimerClockSource : uint8_t {
    Xtal = SYSTIMER_CLK_SRC_XTAL,
    Default = SYSTIMER_CLK_SRC_DEFAULT,
};
#endif

IDF_CPP_EXPORT enum class GptimerClockSource : uint8_t {
    Apb = GPTIMER_CLK_SRC_APB,
#if !defined(CONFIG_IDF_TARGET_ESP32) || !(CONFIG_IDF_TARGET_ESP32)
    Xtal = GPTIMER_CLK_SRC_XTAL,
#endif
    Default = GPTIMER_CLK_SRC_DEFAULT,
};

IDF_CPP_EXPORT enum class LcdClockSource : uint8_t {
    Pll160M = LCD_CLK_SRC_PLL160M,
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
    Pll240M = LCD_CLK_SRC_PLL240M,
    Xtal = LCD_CLK_SRC_XTAL,
#endif
    Default = LCD_CLK_SRC_DEFAULT,
};

#if defined(SOC_LCDCAM_CAM_SUPPORTED) && (SOC_LCDCAM_CAM_SUPPORTED)
IDF_CPP_EXPORT enum class CamClockSource : uint8_t {
    Pll160M = CAM_CLK_SRC_PLL160M,
    Pll240M = CAM_CLK_SRC_PLL240M,
    Xtal = CAM_CLK_SRC_XTAL,
    Default = CAM_CLK_SRC_DEFAULT,
};
#endif

IDF_CPP_EXPORT enum class RmtClockSource : uint8_t {
    Apb = RMT_CLK_SRC_APB,
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
    RcFast = RMT_CLK_SRC_RC_FAST,
    Xtal = RMT_CLK_SRC_XTAL,
#else
    RefTick = RMT_CLK_SRC_REF_TICK,
#endif
    Default = RMT_CLK_SRC_DEFAULT,
};

IDF_CPP_EXPORT enum class PcntClockSource : uint8_t {
    Apb = PCNT_CLK_SRC_APB,
    Default = PCNT_CLK_SRC_DEFAULT,
};

#if defined(SOC_TEMP_SENSOR_SUPPORTED) && (SOC_TEMP_SENSOR_SUPPORTED)
IDF_CPP_EXPORT enum class TempSensorClockSource : uint8_t {
    RcFast = TEMPERATURE_SENSOR_CLK_SRC_RC_FAST,
    Default = TEMPERATURE_SENSOR_CLK_SRC_DEFAULT,
};
#endif

IDF_CPP_EXPORT enum class UartLegacyClockSource : uint8_t {
    Apb = UART_SCLK_APB,
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
    Rtc = UART_SCLK_RTC,
    Xtal = UART_SCLK_XTAL,
#else
    RefTick = UART_SCLK_REF_TICK,
#endif
    Default = UART_SCLK_DEFAULT,
};

#if defined(SOC_MCPWM_SUPPORTED) && (SOC_MCPWM_SUPPORTED)
IDF_CPP_EXPORT enum class McpwmTimerClockSource : uint8_t {
    Pll160M = MCPWM_TIMER_CLK_SRC_PLL160M,
    Default = MCPWM_TIMER_CLK_SRC_DEFAULT,
};

IDF_CPP_EXPORT enum class McpwmCaptureClockSource : uint8_t {
    Apb = MCPWM_CAPTURE_CLK_SRC_APB,
    Default = MCPWM_CAPTURE_CLK_SRC_DEFAULT,
};

IDF_CPP_EXPORT enum class McpwmCarrierClockSource : uint8_t {
    Pll160M = MCPWM_CARRIER_CLK_SRC_PLL160M,
    Default = MCPWM_CARRIER_CLK_SRC_DEFAULT,
};
#endif

IDF_CPP_EXPORT enum class I2sClockSource : int8_t {
    Default = I2S_CLK_SRC_DEFAULT,
    Pll160M = I2S_CLK_SRC_PLL_160M,
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
    Pll240M = I2S_CLK_SRC_PLL_240M,
    Xtal = I2S_CLK_SRC_XTAL,
    External = I2S_CLK_SRC_EXTERNAL,
#else
    Apll = I2S_CLK_SRC_APLL,
#endif
};

IDF_CPP_EXPORT enum class I2cClockSource : uint8_t {
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
    Xtal = I2C_CLK_SRC_XTAL,
    RcFast = I2C_CLK_SRC_RC_FAST,
#elif defined(CONFIG_IDF_TARGET_ESP32S2) && (CONFIG_IDF_TARGET_ESP32S2)
    Apb = I2C_CLK_SRC_APB,
    RefTick = I2C_CLK_SRC_REF_TICK,
#else
    Apb = I2C_CLK_SRC_APB,
#endif
    Default = I2C_CLK_SRC_DEFAULT,
};

IDF_CPP_EXPORT enum class SpiClockSource : uint8_t {
    Default = SPI_CLK_SRC_DEFAULT,
    Apb = SPI_CLK_SRC_APB,
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
    Xtal = SPI_CLK_SRC_XTAL,
#endif
};

IDF_CPP_EXPORT enum class SdmClockSource : uint8_t {
    Apb = SDM_CLK_SRC_APB,
    Default = SDM_CLK_SRC_DEFAULT,
};

#if defined(SOC_GPIO_SUPPORT_PIN_GLITCH_FILTER) && (SOC_GPIO_SUPPORT_PIN_GLITCH_FILTER)
IDF_CPP_EXPORT enum class GlitchFilterClockSource : uint8_t {
    Apb = GLITCH_FILTER_CLK_SRC_APB,
    Default = GLITCH_FILTER_CLK_SRC_DEFAULT,
};
#endif

#if defined(SOC_DAC_SUPPORTED) && (SOC_DAC_SUPPORTED)
IDF_CPP_EXPORT enum class DacDigiClockSource : uint8_t {
#if defined(CONFIG_IDF_TARGET_ESP32) && (CONFIG_IDF_TARGET_ESP32)
    PllD2 = DAC_DIGI_CLK_SRC_PLLD2,
#else
    Apb = DAC_DIGI_CLK_SRC_APB,
#endif
    Apll = DAC_DIGI_CLK_SRC_APLL,
    Default = DAC_DIGI_CLK_SRC_DEFAULT,
};

IDF_CPP_EXPORT enum class DacCosineClockSource : uint8_t {
    RtcFast = DAC_COSINE_CLK_SRC_RTC_FAST,
    Default = DAC_COSINE_CLK_SRC_DEFAULT,
};
#endif

IDF_CPP_EXPORT enum class TwaiClockSource : uint8_t {
    Apb = TWAI_CLK_SRC_APB,
    Default = TWAI_CLK_SRC_DEFAULT,
};

IDF_CPP_EXPORT enum class AdcDigiClockSource : uint8_t {
#if defined(CONFIG_IDF_TARGET_ESP32) && (CONFIG_IDF_TARGET_ESP32)
    PllF160M = ADC_DIGI_CLK_SRC_PLL_F160M,
    Apll = ADC_DIGI_CLK_SRC_APLL,
#elif defined(CONFIG_IDF_TARGET_ESP32S2) && (CONFIG_IDF_TARGET_ESP32S2)
    Apb = ADC_DIGI_CLK_SRC_APB,
    Apll = ADC_DIGI_CLK_SRC_APLL,
#else
    Apb = ADC_DIGI_CLK_SRC_APB,
    PllF240M = ADC_DIGI_CLK_SRC_PLL_F240M,
#endif
    Default = ADC_DIGI_CLK_SRC_DEFAULT,
};

IDF_CPP_EXPORT enum class AdcRtcClockSource : uint8_t {
    RcFast = ADC_RTC_CLK_SRC_RC_FAST,
    Default = ADC_RTC_CLK_SRC_DEFAULT,
};

IDF_CPP_EXPORT enum class MwdtClockSource : uint8_t {
    Apb = MWDT_CLK_SRC_APB,
    Default = MWDT_CLK_SRC_DEFAULT,
};

/// Present on all `S0` and `S1` targets (`esp32`, `esp32s2`, `esp32s3` per `ARB-008`).
IDF_CPP_EXPORT enum class LedcClockSource : uint8_t {
    Auto = LEDC_AUTO_CLK,
    Apb = LEDC_USE_APB_CLK,
    RcFast = LEDC_USE_RC_FAST_CLK,
#if !defined(CONFIG_IDF_TARGET_ESP32S3) || !(CONFIG_IDF_TARGET_ESP32S3)
    RefTick = LEDC_USE_REF_TICK,
#endif
#if !defined(CONFIG_IDF_TARGET_ESP32) || !(CONFIG_IDF_TARGET_ESP32)
    Xtal = LEDC_USE_XTAL_CLK,
#endif
};

#if defined(SOC_SDMMC_HOST_SUPPORTED) && (SOC_SDMMC_HOST_SUPPORTED)
IDF_CPP_EXPORT enum class SdmmcClockSource : uint8_t {
    Default = SDMMC_CLK_SRC_DEFAULT,
    Pll160M = SDMMC_CLK_SRC_PLL160M,
#if defined(CONFIG_IDF_TARGET_ESP32S3) && (CONFIG_IDF_TARGET_ESP32S3)
    Xtal = SDMMC_CLK_SRC_XTAL,
#endif
};
#endif

} // namespace idf_cpp::sys
