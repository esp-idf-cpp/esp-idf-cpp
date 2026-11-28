#pragma once

/**
 * @file task_wdt.hpp
 * @brief RAII Task Watchdog Timer (TWDT) subscriptions, DRAM-safe users, and guarded trigger diagnostics.
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "freertos/task.h"
#include "esp_task_wdt.h"
#include "idf_cpp/core/callback_and_isr.hpp"
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/handle.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/soc_caps.hpp"
#include "idf_cpp/core/string_and_bytes.hpp"
#include "sdkconfig.h" // IWYU pragma: keep

namespace idf_cpp::sys {

#if defined(CONFIG_ESP_TASK_WDT_EN) && (CONFIG_ESP_TASK_WDT_EN)
IDF_CPP_EXPORT inline constexpr bool kHasTaskWdt = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasTaskWdt = false;
#endif

IDF_CPP_EXPORT inline constexpr uint32_t kAllCoresMask = (1U << idf_cpp::caps::kCpuCores) - 1U;

IDF_CPP_EXPORT template <uint32_t... CoreIds>
    requires((CoreIds < idf_cpp::caps::kCpuCores) && ...)
inline constexpr uint32_t kCoreMask = ((1U << CoreIds) | ... | 0U);

/// Declaration-order TWDT configuration wrapping `esp_task_wdt_config_t`.
IDF_CPP_EXPORT struct TaskWdtConfig {
    std::chrono::milliseconds timeout{5000};
    uint32_t idle_core_mask{0U};
    bool trigger_panic{false};
};

namespace detail {

template <FixedString Name>
static zstring_view task_wdt_dram_name() noexcept {
    // Internal-linkage static storage avoids GCC COMDAT eviction while keeping name DRAM-resident.
    static const IDF_CPP_DRAM_ATTR FixedString<Name.capacity() + 1U> kDramName = Name;
    return zstring_view{kDramName};
}

} // namespace detail

/// HandleTraits for `esp_task_wdt_user_handle_t` (unsubscribes via `esp_task_wdt_delete_user`).
IDF_CPP_EXPORT struct TaskWdtUserTraits {
    using Pointer = esp_task_wdt_user_handle_t;

    [[nodiscard]] static constexpr Pointer invalid() noexcept { return nullptr; }
    static void destroy(Pointer handle) noexcept;
};

static_assert(HandleTraits<TaskWdtUserTraits>,
              "TaskWdtUserTraits must satisfy idf_cpp::HandleTraits");

/**
 * @brief Move-only RAII subscription for a FreeRTOS task on the TWDT.
 *
 * Contracts:
 * - `feed()` verifies the calling task matches the subscribed `TaskHandle_t`
 *   (returns `Error::invalid_state()` if empty, `Error::invalid_arg()` from another task).
 * - `subscribe(nullptr)` is rejected; use `subscribe_current()` for the calling task.
 */
IDF_CPP_EXPORT class [[nodiscard]] TaskWdtSubscription {
public:
    TaskWdtSubscription() noexcept = default;
    TaskWdtSubscription(const TaskWdtSubscription &) =
        delete("TaskWdtSubscription is move-only");
    TaskWdtSubscription &operator=(const TaskWdtSubscription &) =
        delete("TaskWdtSubscription is move-only");

    TaskWdtSubscription(TaskWdtSubscription &&other) noexcept;
    TaskWdtSubscription &operator=(TaskWdtSubscription &&other) noexcept;
    ~TaskWdtSubscription() noexcept;

    [[nodiscard]] static Result<TaskWdtSubscription> subscribe_current() noexcept;
    [[nodiscard]] static Result<TaskWdtSubscription> subscribe(TaskHandle_t task) noexcept;
    static Result<TaskWdtSubscription> subscribe(std::nullptr_t) =
        delete("TaskWdtSubscription::subscribe rejects nullptr; use subscribe_current()");

    [[nodiscard]] Status feed() noexcept;
    [[nodiscard]] Status unsubscribe() noexcept;
    [[nodiscard]] TaskHandle_t native_handle() const noexcept;
    [[nodiscard]] bool is_subscribed() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    explicit TaskWdtSubscription(TaskHandle_t task) noexcept;

    TaskHandle_t task_handle_{nullptr};
};

/**
 * @brief Move-only RAII TWDT user entry backed by `UniqueHandle<TaskWdtUserTraits>`.
 *
 * Contracts:
 * - `esp_task_wdt_add_user()` stores the raw `user_name` pointer WITHOUT copying.
 * - Prefer `create<"name">()` which allocates static DRAM storage with infinite lifetime.
 * - `create(persistent_name)` requires caller-guaranteed DRAM-resident lifetime outliving
 *   this handle (and any TWDT timeout diagnostics before `unsubscribe()`).
 */
IDF_CPP_EXPORT class [[nodiscard]] TaskWdtUser {
public:
    TaskWdtUser() noexcept = default;

    template <FixedString Name>
    [[nodiscard]] static Result<TaskWdtUser> create() noexcept {
        return create(detail::task_wdt_dram_name<Name>());
    }

    [[nodiscard]] static Result<TaskWdtUser> create(zstring_view persistent_name) noexcept;

    [[nodiscard]] Status feed() noexcept;
    [[nodiscard]] Status unsubscribe() noexcept;
    [[nodiscard]] esp_task_wdt_user_handle_t native_handle() const noexcept;
    [[nodiscard]] bool is_subscribed() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    explicit TaskWdtUser(UniqueHandle<TaskWdtUserTraits> handle) noexcept;

    UniqueHandle<TaskWdtUserTraits> handle_{};
};

/**
 * @brief Task Watchdog Timer global lifecycle and diagnostics facade.
 *
 * Contracts:
 * - Requires `kHasTaskWdt == true` (`CONFIG_ESP_TASK_WDT_EN=y`); `init()`/`reconfigure()`/`deinit()`
 *   must be called after scheduler start and serialized by the caller.
 * - `deinit()` fails if non-idle tasks or users remain subscribed.
 * - Applications may define the weak C ISR hook `extern "C" void esp_task_wdt_isr_user_handler(void)`
 *   (strictly IRAM/ISR-safe: no `ESP_LOGx`, no Flash calls, no heap allocation).
 */
IDF_CPP_EXPORT struct TaskWdt {
    [[nodiscard]] static Status init(const TaskWdtConfig &config) noexcept;
    [[nodiscard]] static Status reconfigure(const TaskWdtConfig &config) noexcept;
    [[nodiscard]] static Status deinit() noexcept;
    [[nodiscard]] static Result<bool> is_task_subscribed(TaskHandle_t task = nullptr) noexcept;

    /**
     * @brief Streams triggered TWDT task/user descriptions line-by-line (task-context only).
     *
     * Guards against uninitialized TWDT (`esp_task_wdt_status(nullptr) == ESP_ERR_INVALID_STATE`),
     * returning `Error::invalid_state()` instead of dereferencing a null `p_twdt_obj`.
     * Returns `Error::fail()` if no tasks/users were triggered.
     */
    [[nodiscard]] static Status
    print_triggered_tasks(FunctionRef<void(std::string_view) noexcept> on_line,
                          int *cpus_fail = nullptr) noexcept;

    /// Same uninitialized guard as `print_triggered_tasks()`, routing lines to `ESP_EARLY_LOGE`.
    [[nodiscard]] static Status print_triggered_tasks_early_log(int *cpus_fail = nullptr) noexcept;
};

} // namespace idf_cpp::sys
