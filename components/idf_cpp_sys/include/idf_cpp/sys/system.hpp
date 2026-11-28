#pragma once

/**
 * @file system.hpp
 * @brief Reset reason, restart/abort, heap stats, RAII shutdown handlers, and Kconfig-guarded task defaults.
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "esp_system.h"
#include "esp_task.h"
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/string_and_bytes.hpp"
#include "idf_cpp/core/traits_and_units.hpp"
#include "sdkconfig.h" // IWYU pragma: keep

namespace idf_cpp::sys {

/**
 * @brief Normalized chip reset reasons wrapping `esp_reset_reason_t`.
 *
 * `ResetReason::Ext` is not produced on classic ESP32 (`S0`).
 */
IDF_CPP_EXPORT enum class ResetReason : uint8_t {
    Unknown = ESP_RST_UNKNOWN,
    PowerOn = ESP_RST_POWERON,
    Ext = ESP_RST_EXT,
    Sw = ESP_RST_SW,
    Panic = ESP_RST_PANIC,
    IntWdt = ESP_RST_INT_WDT,
    TaskWdt = ESP_RST_TASK_WDT,
    Wdt = ESP_RST_WDT,
    DeepSleep = ESP_RST_DEEPSLEEP,
    Brownout = ESP_RST_BROWNOUT,
    Sdio = ESP_RST_SDIO,
    Usb = ESP_RST_USB,
    Jtag = ESP_RST_JTAG,
    Efuse = ESP_RST_EFUSE,
    PwrGlitch = ESP_RST_PWR_GLITCH,
    CpuLockup = ESP_RST_CPU_LOCKUP,
};

/// Non-throwing shutdown callback executed in LIFO order during `restart()`.
IDF_CPP_EXPORT using ShutdownHandlerFn = void (*)() noexcept;

/// Maximum concurrent shutdown handlers supported by ESP-IDF (`SHUTDOWN_HANDLERS_NO`).
IDF_CPP_EXPORT inline constexpr std::size_t kMaxShutdownHandlers = 5U;

/**
 * @brief Move-only RAII registration guard for `esp_register_shutdown_handler()`.
 *
 * Contracts:
 * - Handlers run in LIFO registration order ONLY on clean `restart()`, never on panic,
 *   WDT reset, `system_abort()`, or deep sleep.
 * - `register_handler()` fails with `Error::invalid_arg()` on null, `Error::invalid_state()`
 *   if already registered, and `Error::no_mem()` once `kMaxShutdownHandlers` slots are full.
 * - Destructor unregisters on best-effort basis; call `unregister()` explicitly to observe errors.
 */
IDF_CPP_EXPORT class [[nodiscard]] ShutdownHandlerGuard {
public:
    ShutdownHandlerGuard() noexcept = default;
    ShutdownHandlerGuard(const ShutdownHandlerGuard &) =
        delete("ShutdownHandlerGuard owns a unique shutdown handler slot");
    ShutdownHandlerGuard &operator=(const ShutdownHandlerGuard &) =
        delete("ShutdownHandlerGuard owns a unique shutdown handler slot");

    ShutdownHandlerGuard(ShutdownHandlerGuard &&other) noexcept;
    ShutdownHandlerGuard &operator=(ShutdownHandlerGuard &&other) noexcept;
    ~ShutdownHandlerGuard() noexcept;

    [[nodiscard]] static Result<ShutdownHandlerGuard> register_handler(ShutdownHandlerFn fn) noexcept;
    static Result<ShutdownHandlerGuard> register_handler(std::nullptr_t) =
        delete("shutdown handler callback must be non-null");

    [[nodiscard]] Status unregister() noexcept;
    [[nodiscard]] ShutdownHandlerFn release() noexcept;
    [[nodiscard]] bool is_registered() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    explicit ShutdownHandlerGuard(ShutdownHandlerFn fn) noexcept;

    ShutdownHandlerFn fn_{nullptr};
};

IDF_CPP_EXPORT [[nodiscard]] ResetReason reset_reason() noexcept;

IDF_CPP_EXPORT [[nodiscard]] constexpr std::string_view to_string(ResetReason reason) noexcept {
    switch (reason) {
    case ResetReason::Unknown:
        return "UNKNOWN";
    case ResetReason::PowerOn:
        return "POWERON";
    case ResetReason::Ext:
        return "EXT";
    case ResetReason::Sw:
        return "SW";
    case ResetReason::Panic:
        return "PANIC";
    case ResetReason::IntWdt:
        return "INT_WDT";
    case ResetReason::TaskWdt:
        return "TASK_WDT";
    case ResetReason::Wdt:
        return "WDT";
    case ResetReason::DeepSleep:
        return "DEEPSLEEP";
    case ResetReason::Brownout:
        return "BROWNOUT";
    case ResetReason::Sdio:
        return "SDIO";
    case ResetReason::Usb:
        return "USB";
    case ResetReason::Jtag:
        return "JTAG";
    case ResetReason::Efuse:
        return "EFUSE";
    case ResetReason::PwrGlitch:
        return "PWR_GLITCH";
    case ResetReason::CpuLockup:
        return "CPU_LOCKUP";
    }
    return "UNKNOWN";
}

/// Invokes registered shutdown handlers in LIFO order and resets both CPUs (never returns).
IDF_CPP_EXPORT [[noreturn]] void restart() noexcept;

/**
 * @brief Triggers a software panic abort with diagnostic text (never returns).
 *
 * @warning `details` MUST be DRAM-resident (e.g., `IDF_CPP_DRAM_STR_LITERAL`) if called
 *          while Flash cache may be disabled (SPI Flash write / ISR context).
 */
IDF_CPP_EXPORT [[noreturn]] void system_abort(zstring_view details) noexcept;

/// Returns total available heap across all allocatable regions (may exceed largest contiguous block).
IDF_CPP_EXPORT [[nodiscard]] Bytes free_heap_size() noexcept;

/// Returns available internal DRAM heap bytes (DMA/ISR-capable regions exclude PSRAM).
IDF_CPP_EXPORT [[nodiscard]] Bytes free_internal_heap_size() noexcept;

/// Returns lifetime low-water mark of total free heap bytes since boot.
IDF_CPP_EXPORT [[nodiscard]] Bytes minimum_free_heap_size() noexcept;

/**
 * @brief System task priority and stack defaults from `esp_task.h`.
 *
 * Subsystem-specific constants (`kTimer*`, `kEvent*`, `kTcpip*`, `kMain*`) are
 * Kconfig-guarded so `MINIMAL_BUILD ON` builds without `lwip` or `esp_timer` succeed.
 */
namespace task_defaults {

IDF_CPP_EXPORT inline constexpr UBaseType_t kPrioMin = ESP_TASK_PRIO_MIN;
IDF_CPP_EXPORT inline constexpr UBaseType_t kPrioMax = ESP_TASK_PRIO_MAX;
IDF_CPP_EXPORT inline constexpr Bytes kExtraStackBytes{TASK_EXTRA_STACK_SIZE};
IDF_CPP_EXPORT inline constexpr UBaseType_t kBtControllerPrio = ESP_TASK_BT_CONTROLLER_PRIO;
IDF_CPP_EXPORT inline constexpr Bytes kBtControllerStackBytes{ESP_TASK_BT_CONTROLLER_STACK};
IDF_CPP_EXPORT inline constexpr Bytes kPingStackBytes{ESP_TASK_PING_STACK};

#if defined(CONFIG_ESP_TIMER_TASK_STACK_SIZE)
IDF_CPP_EXPORT inline constexpr UBaseType_t kTimerPrio = ESP_TASK_TIMER_PRIO;
IDF_CPP_EXPORT inline constexpr Bytes kTimerStackBytes{ESP_TASK_TIMER_STACK};
#endif

#if defined(CONFIG_ESP_SYSTEM_EVENT_TASK_STACK_SIZE)
IDF_CPP_EXPORT inline constexpr UBaseType_t kEventPrio = ESP_TASKD_EVENT_PRIO;
IDF_CPP_EXPORT inline constexpr Bytes kEventStackBytes{ESP_TASKD_EVENT_STACK};
#endif

#if defined(CONFIG_LWIP_TCPIP_TASK_PRIO) && defined(CONFIG_LWIP_TCPIP_TASK_STACK_SIZE)
IDF_CPP_EXPORT inline constexpr UBaseType_t kTcpipPrio = ESP_TASK_TCPIP_PRIO;
IDF_CPP_EXPORT inline constexpr Bytes kTcpipStackBytes{ESP_TASK_TCPIP_STACK};
#endif

#if defined(CONFIG_ESP_MAIN_TASK_STACK_SIZE) && defined(CONFIG_ESP_MAIN_TASK_AFFINITY)
IDF_CPP_EXPORT inline constexpr UBaseType_t kMainPrio = ESP_TASK_MAIN_PRIO;
IDF_CPP_EXPORT inline constexpr Bytes kMainStackBytes{ESP_TASK_MAIN_STACK};
IDF_CPP_EXPORT inline constexpr BaseType_t kMainCoreAffinity = static_cast<BaseType_t>(ESP_TASK_MAIN_CORE);
#endif

} // namespace task_defaults

} // namespace idf_cpp::sys
