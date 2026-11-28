#pragma once

/**
 * @file config.hpp
 * @brief Normalized IDF FreeRTOS configuration traits, SMP guard, and execution-context utilities.
 *
 * Verification Status: Contract-Verified [Mode B+]
 *
 * Enforces the IDF FreeRTOS (`!CONFIG_FREERTOS_SMP`) baseline and centralizes normalized
 * `constexpr` kernel/port traits and ISR/core execution-context queries shared across `idf_cpp::rtos`.
 */

#include <cstddef>
#include <cstdint>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "idf_cpp/core/callback_and_isr.hpp"
#include "idf_cpp/core/export.hpp"
#include "sdkconfig.h" // IWYU pragma: keep

#if defined(CONFIG_FREERTOS_SMP) && (CONFIG_FREERTOS_SMP)
#error "idf_cpp_rtos requires IDF FreeRTOS (CONFIG_FREERTOS_SMP=n); experimental Amazon SMP kernel is not supported in v1"
#endif

namespace idf_cpp::rtos {

namespace config {

IDF_CPP_EXPORT inline constexpr uint32_t kTickRateHz = static_cast<uint32_t>(configTICK_RATE_HZ);
IDF_CPP_EXPORT inline constexpr UBaseType_t kMaxPriorities =
    static_cast<UBaseType_t>(configMAX_PRIORITIES);
IDF_CPP_EXPORT inline constexpr uint32_t kCoreCount = static_cast<uint32_t>(configNUMBER_OF_CORES);
IDF_CPP_EXPORT inline constexpr uint32_t kActiveCores = kCoreCount;
IDF_CPP_EXPORT inline constexpr std::size_t kMaxTaskNameLen =
    static_cast<std::size_t>(configMAX_TASK_NAME_LEN);
IDF_CPP_EXPORT inline constexpr std::size_t kMinimalStackSize =
    static_cast<std::size_t>(configMINIMAL_STACK_SIZE);
IDF_CPP_EXPORT inline constexpr std::size_t kIsrStackSize =
    static_cast<std::size_t>(configISR_STACK_SIZE);
IDF_CPP_EXPORT inline constexpr std::size_t kStackAlignment =
    static_cast<std::size_t>(portBYTE_ALIGNMENT);
IDF_CPP_EXPORT inline constexpr UBaseType_t kNotifyArrayEntries =
    static_cast<UBaseType_t>(configTASK_NOTIFICATION_ARRAY_ENTRIES);

#if defined(CONFIG_FREERTOS_THREAD_LOCAL_STORAGE_POINTERS)
/// User-addressable TLSP slot count (doubled internally when TLSP deletion callbacks are enabled).
/// Slot 0 is reserved by ESP-IDF for `pthread` thread-local storage.
IDF_CPP_EXPORT inline constexpr UBaseType_t kTlsSlotCount =
    static_cast<UBaseType_t>(CONFIG_FREERTOS_THREAD_LOCAL_STORAGE_POINTERS);
#else
IDF_CPP_EXPORT inline constexpr UBaseType_t kTlsSlotCount =
    static_cast<UBaseType_t>(configNUM_THREAD_LOCAL_STORAGE_POINTERS);
#endif

#if defined(configUSE_TIMERS) && (configUSE_TIMERS == 1)
IDF_CPP_EXPORT inline constexpr bool kHasTimers = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasTimers = false;
#endif

#if defined(INCLUDE_xTimerPendFunctionCall) && (INCLUDE_xTimerPendFunctionCall == 1)
IDF_CPP_EXPORT inline constexpr bool kHasPendFunctionCall = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasPendFunctionCall = false;
#endif

#if defined(configUSE_TRACE_FACILITY) && (configUSE_TRACE_FACILITY == 1)
IDF_CPP_EXPORT inline constexpr bool kHasTraceFacility = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasTraceFacility = false;
#endif

#if defined(configSUPPORT_STATIC_ALLOCATION) && (configSUPPORT_STATIC_ALLOCATION == 1)
IDF_CPP_EXPORT inline constexpr bool kHasStaticAllocation = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasStaticAllocation = false;
#endif

#if defined(configSUPPORT_DYNAMIC_ALLOCATION) && (configSUPPORT_DYNAMIC_ALLOCATION == 1)
IDF_CPP_EXPORT inline constexpr bool kHasDynamicAllocation = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasDynamicAllocation = false;
#endif

#if defined(CONFIG_FREERTOS_TLSP_DELETION_CALLBACKS) && (CONFIG_FREERTOS_TLSP_DELETION_CALLBACKS)
IDF_CPP_EXPORT inline constexpr bool kHasTlspDeletionCallbacks = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasTlspDeletionCallbacks = false;
#endif

#if defined(CONFIG_FREERTOS_SMP) && (CONFIG_FREERTOS_SMP)
IDF_CPP_EXPORT inline constexpr bool kHasSmpKernel = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasSmpKernel = false;
#endif

} // namespace config

/// Returns `true` when executing in a Low/Mid-level or tick ISR (`xPortInIsrContext()`);
/// high-priority Level-4/5 Xtensa interrupts cannot safely invoke C APIs (`IDF_CPP_IRAM_ATTR` in `.cpp`).
IDF_CPP_EXPORT [[nodiscard]] bool in_isr_context() noexcept;

/// Queries from a high-priority ISR whether the interrupted context was a Low/Mid-level ISR.
IDF_CPP_EXPORT [[nodiscard]] bool interrupted_from_isr_context() noexcept;

/// Returns `true` only when `PS.INTLEVEL == 0` (neither inside an ISR nor inside a critical section).
IDF_CPP_EXPORT [[nodiscard]] IDF_CPP_FORCE_INLINE bool can_yield() noexcept {
    return xPortCanYield();
}

/// Instantaneous hardware core ID (`0` or `1`); unpinned tasks may migrate unless inside a critical section.
IDF_CPP_EXPORT [[nodiscard]] IDF_CPP_FORCE_INLINE uint8_t current_core_id() noexcept {
    return static_cast<uint8_t>(xPortGetCoreID());
}

/**
 * @brief Requests a deferred context switch on ISR exit if `token.yield_requested()` is set.
 *
 * Implemented out-of-line with `IDF_CPP_IRAM_ATTR` in `.cpp` to isolate `portYIELD_FROM_ISR`'s
 * GNU statement expression (`({...})`) from C++26 headers (`CHARTER-005`).
 */
IDF_CPP_EXPORT void yield_from_isr(core::IsrYieldToken &token) noexcept;

/// Requests a deferred context switch on ISR exit when `ctx.yield_token()` recorded a woken task.
IDF_CPP_EXPORT IDF_CPP_FORCE_INLINE void yield_from_isr(core::IsrContext ctx) noexcept {
    yield_from_isr(ctx.yield_token());
}

} // namespace idf_cpp::rtos
