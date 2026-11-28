#pragma once

/**
 * @file time.hpp
 * @brief Overflow-free `<chrono>` tick conversions, `Timeout` value semantics, and `TickClock`.
 *
 * Verification Status: Contract-Verified [Mode B+]
 *
 * Guarantees finite positive durations round up via ceiling (`>= 1` tick) and saturate to
 * `kMaxFiniteDelay` (`portMAX_DELAY - 1`) without intermediate overflow, preserving `portMAX_DELAY`
 * strictly for `kWaitForever` / `Duration::max()` (`AUD-006`).
 */

#include <chrono>
#include <cstdint>
#include <limits>
#include <ratio>
#include <type_traits>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "idf_cpp/core/callback_and_isr.hpp"
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/rtos/config.hpp"

namespace idf_cpp::rtos {

IDF_CPP_EXPORT using Milliseconds = std::chrono::milliseconds;
IDF_CPP_EXPORT using TickDuration = std::chrono::duration<TickType_t, std::ratio<1, config::kTickRateHz>>;

IDF_CPP_EXPORT inline constexpr TickType_t kNoWait = 0U;
IDF_CPP_EXPORT inline constexpr TickType_t kMaxDelay = portMAX_DELAY;
/// Maximum finite tick count (`portMAX_DELAY - 1`); distinguishes long waits from infinite blocking.
IDF_CPP_EXPORT inline constexpr TickType_t kMaxFiniteDelay =
    static_cast<TickType_t>(portMAX_DELAY - 1U);

IDF_CPP_EXPORT struct NoWaitTag {};
IDF_CPP_EXPORT inline constexpr NoWaitTag kNoWaitTag{};

IDF_CPP_EXPORT struct WaitForeverTag {};
IDF_CPP_EXPORT inline constexpr WaitForeverTag kWaitForever{};

IDF_CPP_EXPORT inline constexpr Milliseconds kNoWaitMs{0};
IDF_CPP_EXPORT inline constexpr Milliseconds kWaitForeverMs = Milliseconds::max();

/**
 * @brief Converts a `<chrono>` duration to FreeRTOS ticks using overflow-free ceiling math.
 *
 * Contracts:
 * - Non-positive or NaN durations yield `0` (`kNoWait`).
 * - `Duration::max()` and `+infinity` yield `kMaxDelay` (`portMAX_DELAY`).
 * - Positive finite sub-tick durations round up to `>= 1` tick so finite waits never silently
 *   become non-blocking polls.
 * - Positive finite durations exceeding `kMaxFiniteDelay` saturate to `kMaxFiniteDelay` (never
 *   `portMAX_DELAY`).
 */
IDF_CPP_EXPORT template <typename Rep, typename Period>
[[nodiscard]] constexpr TickType_t to_ticks(std::chrono::duration<Rep, Period> dur) noexcept {
    using Dur = std::chrono::duration<Rep, Period>;
    if (!(dur > Dur::zero())) {
        return kNoWait;
    }
    if (dur == Dur::max()) {
        return kMaxDelay;
    }
    if constexpr (std::numeric_limits<Rep>::has_infinity) {
        if (dur.count() >= std::numeric_limits<Rep>::infinity()) {
            return kMaxDelay;
        }
    }

    using ScaleRatio = std::ratio_multiply<Period, std::ratio<config::kTickRateHz, 1>>;
    constexpr uint64_t kMul = static_cast<uint64_t>(ScaleRatio::num);
    constexpr uint64_t kDiv = static_cast<uint64_t>(ScaleRatio::den);
    constexpr uint64_t kMaxFin = static_cast<uint64_t>(kMaxFiniteDelay);

    if constexpr (std::is_floating_point_v<Rep>) {
        const long double scaled =
            static_cast<long double>(dur.count()) * static_cast<long double>(kMul) /
            static_cast<long double>(kDiv);
        if (scaled >= static_cast<long double>(kMaxFin)) {
            return kMaxFiniteDelay;
        }
        uint64_t ticks = static_cast<uint64_t>(scaled);
        if (static_cast<long double>(ticks) < scaled) {
            ++ticks;
        }
        if (ticks == 0U) {
            return static_cast<TickType_t>(1U);
        }
        if (ticks >= kMaxFin) {
            return kMaxFiniteDelay;
        }
        return static_cast<TickType_t>(ticks);
    } else {
        const uint64_t raw_count = static_cast<uint64_t>(dur.count());
        const uint64_t quot = raw_count / kDiv;
        const uint64_t rem = raw_count % kDiv;
        if (quot > kMaxFin / kMul) {
            return kMaxFiniteDelay;
        }
        const uint64_t base_ticks = quot * kMul;
        uint64_t rem_ticks = 0U;
        if (rem > 0U) {
            if (rem <= (std::numeric_limits<uint64_t>::max() - (kDiv - 1U)) / kMul) {
                rem_ticks = (rem * kMul + (kDiv - 1U)) / kDiv;
            } else {
                const uint64_t q_mul = kMul / kDiv;
                const uint64_t r_mul = kMul % kDiv;
                if (q_mul > 0U && rem > kMaxFin / q_mul) {
                    return kMaxFiniteDelay;
                }
                const uint64_t hi = rem * q_mul;
                const uint64_t lo =
                    (r_mul == 0U)
                        ? 0U
                        : ((rem <= (std::numeric_limits<uint64_t>::max() - (kDiv - 1U)) / r_mul)
                               ? ((rem * r_mul + (kDiv - 1U)) / kDiv)
                               : kMaxFin);
                if (lo > kMaxFin - hi) {
                    return kMaxFiniteDelay;
                }
                rem_ticks = hi + lo;
            }
        }
        if (rem_ticks > kMaxFin - base_ticks) {
            return kMaxFiniteDelay;
        }
        const uint64_t total = base_ticks + rem_ticks;
        return (total == 0U) ? static_cast<TickType_t>(1U) : static_cast<TickType_t>(total);
    }
}

/// Converts FreeRTOS ticks back to milliseconds (`kMaxDelay` maps to `kWaitForeverMs`).
IDF_CPP_EXPORT [[nodiscard]] constexpr Milliseconds ticks_to_ms(TickType_t ticks) noexcept {
    if (ticks == kMaxDelay) {
        return kWaitForeverMs;
    }
    const uint64_t ms =
        (static_cast<uint64_t>(ticks) * 1000ULL) / static_cast<uint64_t>(config::kTickRateHz);
    if (ms >= static_cast<uint64_t>(kWaitForeverMs.count())) {
        return kWaitForeverMs;
    }
    return Milliseconds{static_cast<Milliseconds::rep>(ms)};
}

/**
 * @brief Trivially copyable FreeRTOS timeout argument (`sizeof == sizeof(TickType_t)`).
 *
 * Implicitly constructs from `kNoWaitTag`, `kWaitForever`, and any `std::chrono::duration`.
 */
IDF_CPP_EXPORT class Timeout {
public:
    constexpr Timeout() noexcept = default;
    constexpr Timeout(NoWaitTag) noexcept : ticks_(kNoWait) {}
    constexpr Timeout(WaitForeverTag) noexcept : ticks_(kMaxDelay) {}

    template <typename Rep, typename Period>
    constexpr Timeout(std::chrono::duration<Rep, Period> dur) noexcept : ticks_(to_ticks(dur)) {}

    [[nodiscard]] static constexpr Timeout no_wait() noexcept { return Timeout{kNoWaitTag}; }
    [[nodiscard]] static constexpr Timeout forever() noexcept { return Timeout{kWaitForever}; }
    [[nodiscard]] static constexpr Timeout from_ticks(TickType_t ticks) noexcept {
        return Timeout{ticks, RawTag{}};
    }

    [[nodiscard]] constexpr TickType_t raw_ticks() const noexcept { return ticks_; }
    [[nodiscard]] constexpr bool is_forever() const noexcept { return ticks_ == kMaxDelay; }
    [[nodiscard]] constexpr bool is_no_wait() const noexcept { return ticks_ == kNoWait; }

    [[nodiscard]] friend constexpr bool operator==(Timeout, Timeout) noexcept = default;

private:
    struct RawTag {};
    constexpr Timeout(TickType_t ticks, RawTag) noexcept : ticks_(ticks) {}

    TickType_t ticks_{kNoWait};
};

static_assert(std::is_trivially_copyable_v<Timeout>, "Timeout must remain trivially copyable");
static_assert(sizeof(Timeout) == sizeof(TickType_t),
              "Timeout must match TickType_t size with zero overhead");

/**
 * @brief Monotonic FreeRTOS tick clock satisfying C++ `TrivialClock` constraints.
 *
 * `now_from_isr()` is `IDF_CPP_IRAM_ATTR` in `.cpp` wrapping `xTaskGetTickCountFromISR()`.
 */
IDF_CPP_EXPORT struct TickClock {
    using rep = TickType_t;                                // NOLINT(readability-identifier-naming)
    using period = std::ratio<1, config::kTickRateHz>;     // NOLINT(readability-identifier-naming)
    using duration = TickDuration;                         // NOLINT(readability-identifier-naming)
    using time_point = std::chrono::time_point<TickClock>; // NOLINT(readability-identifier-naming)
    static constexpr bool is_steady = true;                // NOLINT(readability-identifier-naming)

    [[nodiscard]] static time_point now() noexcept;
    [[nodiscard]] static time_point now_from_isr(core::IsrContext ctx) noexcept;
};

} // namespace idf_cpp::rtos
