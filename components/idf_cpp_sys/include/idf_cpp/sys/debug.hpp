#pragma once

/**
 * @file debug.hpp
 * @brief Xtensa stack backtrace helpers and compile-time libunwind availability guard.
 *
 * Excludes orphan `esp_set_breakpoint_if_jtag` (`ARB-001`), deprecated watchpoint helpers
 * (use `C04` `esp_cpu.h`), and unimplemented Xtensa `libunwind.h` (`ARB-010`).
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include "esp_debug_helpers.h"
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"

namespace idf_cpp::sys {

/// Xtensa `S0`/`S1` targets lack `libunwind` support (`UNW_UNKNOWN_TARGET == 1`).
IDF_CPP_EXPORT inline constexpr bool kHasLibunwind = false;

IDF_CPP_EXPORT template <typename Tag = void>
concept HasLibunwind = kHasLibunwind;

/**
 * @brief Stack frame cursor wrapping `esp_backtrace_frame_t`.
 *
 * @warning A frame initialized by `capture_backtrace_start()` is valid ONLY within the
 *          scope and stack frame of the calling function; never return or pass it up-stack.
 */
IDF_CPP_EXPORT struct BacktraceFrame {
    esp_backtrace_frame_t raw{};

    [[nodiscard]] constexpr bool is_last() const noexcept { return raw.next_pc == 0U; }
};

/**
 * @brief Flushes Xtensa register windows and captures the caller's starting frame.
 *
 * Must remain `IDF_CPP_FORCE_INLINE` so `esp_backtrace_get_start()` observes the caller's stack frame.
 */
IDF_CPP_EXPORT IDF_CPP_FORCE_INLINE void capture_backtrace_start(BacktraceFrame &out) noexcept {
    esp_backtrace_get_start(&out.raw.pc, &out.raw.sp, &out.raw.next_pc);
    out.raw.exc_frame = nullptr;
}

/// Steps `frame` one caller frame up-stack; returns `false` if corrupted or at stack root.
IDF_CPP_EXPORT [[nodiscard]] bool next_backtrace_frame(BacktraceFrame &frame) noexcept;

/**
 * @brief Prints the current stack backtrace up to `max_depth` (> 0) frames.
 *
 * Assumes calling task will not migrate cores during unwinding; returns `Error::invalid_arg()`
 * if `max_depth <= 0` or `Error::fail()` if stack memory is corrupted.
 */
IDF_CPP_EXPORT [[nodiscard]] Status print_backtrace(int max_depth = 32) noexcept;

/// Prints backtrace starting from `frame` captured in the same scope; `max_depth > 0`.
IDF_CPP_EXPORT [[nodiscard]] Status print_from_frame(int max_depth, const BacktraceFrame &frame,
                                                 bool panic = false) noexcept;

/**
 * @brief Prints backtraces for all FreeRTOS tasks up to `max_depth` (> 0) frames.
 *
 * @warning Strictly task-context only; caller must ensure no tasks are created or deleted
 *          concurrently while walking task lists.
 */
IDF_CPP_EXPORT [[nodiscard]] Status print_all_tasks_backtrace(int max_depth = 32) noexcept;

} // namespace idf_cpp::sys
