#pragma once

/**
 * @file task.hpp
 * @brief FreeRTOS task handles, notifications, TLSP, scheduler guards, and cooperative RAII tasks.
 *
 * Verification Status: Contract-Verified [Mode B+]
 *
 * Contracts:
 * - Requires IDF FreeRTOS (`CONFIG_FREERTOS_SMP=n`).
 * - Stack sizes in IDF FreeRTOS are always expressed in **bytes** (not words).
 * - `Task::join()` verifies BOTH `eSuspended` AND sibling-core `xTaskGetCurrentTaskHandleForCore`
 *   exit before freeing/deleting the task (`AUD-002`).
 * - `Task::detach()` returns `Error::not_supported()` on `WithCaps` and `Static` tasks (`AUD-002`).
 */

#include <array>
#include <atomic>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <type_traits>
#include <utility>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "freertos/task.h"
#include "idf_cpp/core/callback_and_isr.hpp"
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/string_and_bytes.hpp"
#include "idf_cpp/core/traits_and_units.hpp"
#include "idf_cpp/rtos/config.hpp" // IWYU pragma: export
#include "idf_cpp/rtos/time.hpp"   // IWYU pragma: export
#include "sdkconfig.h"         // IWYU pragma: keep

namespace idf_cpp::rtos {

IDF_CPP_EXPORT inline constexpr uint32_t kTickRateHz = config::kTickRateHz;
IDF_CPP_EXPORT inline constexpr uint32_t kActiveCores = config::kActiveCores;
IDF_CPP_EXPORT inline constexpr core::Bytes kMinStackSize{config::kMinimalStackSize};
IDF_CPP_EXPORT inline constexpr std::size_t kMaxTaskNameLen = config::kMaxTaskNameLen;
IDF_CPP_EXPORT inline constexpr UBaseType_t kNotifyArrayEntries = config::kNotifyArrayEntries;
IDF_CPP_EXPORT inline constexpr UBaseType_t kTlsSlotCount = config::kTlsSlotCount;

/**
 * @brief Overflow-aware multi-step wait deadline tracker wrapping `TimeOut_t`.
 *
 * Captures tick + overflow count via `vTaskSetTimeOutState()` and updates remaining ticks across
 * repeated waits via `xTaskCheckForTimeOut()`.
 */
IDF_CPP_EXPORT class DeadlineTracker {
public:
    DeadlineTracker() noexcept = default;
    explicit DeadlineTracker(Timeout timeout) noexcept;

    void start(Timeout timeout) noexcept;
    [[nodiscard]] bool is_expired() noexcept;
    [[nodiscard]] TickType_t remaining_ticks() const noexcept;
    [[nodiscard]] Timeout remaining() const noexcept;

private:
    TimeOut_t state_{};
    TickType_t remaining_{kNoWait};
};

IDF_CPP_EXPORT enum class CoreId : BaseType_t {
    Cpu0 = 0,
    Cpu1 = 1,
    Any = tskNO_AFFINITY,
};

IDF_CPP_EXPORT [[nodiscard]] constexpr bool is_pinned_core(CoreId core) noexcept {
    const BaseType_t raw = static_cast<BaseType_t>(core);
    return raw >= 0 && raw < static_cast<BaseType_t>(config::kActiveCores);
}

IDF_CPP_EXPORT [[nodiscard]] constexpr bool is_valid_affinity(CoreId core) noexcept {
    return core == CoreId::Any || is_pinned_core(core);
}

/// Strongly typed task priority in `[0, configMAX_PRIORITIES - 1]`.
IDF_CPP_EXPORT class Priority {
public:
    static constexpr UBaseType_t kIdle = tskIDLE_PRIORITY;
    static constexpr UBaseType_t kMax = static_cast<UBaseType_t>(config::kMaxPriorities - 1U);

    constexpr Priority() noexcept = default;

    template <UBaseType_t V>
        requires(V < config::kMaxPriorities)
    [[nodiscard]] static constexpr Priority constant() noexcept {
        return Priority{V};
    }

    [[nodiscard]] static constexpr Result<Priority> create(UBaseType_t value) noexcept {
        if (value >= config::kMaxPriorities) {
            return std::unexpected(Error::invalid_arg());
        }
        return Priority{value};
    }

    [[nodiscard]] static constexpr Priority clamp(UBaseType_t value) noexcept {
        return Priority{value > kMax ? kMax : value};
    }

    [[nodiscard]] static constexpr Priority idle() noexcept { return Priority{kIdle}; }

    [[nodiscard]] constexpr UBaseType_t raw() const noexcept { return value_; }

    [[nodiscard]] friend constexpr bool operator==(Priority, Priority) noexcept = default;
    [[nodiscard]] friend constexpr std::strong_ordering operator<=>(Priority,
                                                                    Priority) noexcept = default;

private:
    constexpr explicit Priority(UBaseType_t val) noexcept : value_(val) {}

    UBaseType_t value_{kIdle};
};

static_assert(std::is_trivially_copyable_v<Priority>,
              "Priority must remain trivially copyable");
static_assert(sizeof(Priority) == sizeof(UBaseType_t),
              "Priority must match UBaseType_t size");

/// Compile-time bounds-checked task notification array index.
IDF_CPP_EXPORT template <UBaseType_t Idx>
    requires(Idx < config::kNotifyArrayEntries)
struct NotifyIndex {
    static constexpr UBaseType_t kIndex = Idx;
};

IDF_CPP_EXPORT inline constexpr NotifyIndex<tskDEFAULT_INDEX_TO_NOTIFY> kDefaultNotifyIndex{};

/// Runtime-validated task notification slot in `[0, configTASK_NOTIFICATION_ARRAY_ENTRIES - 1]`.
IDF_CPP_EXPORT class NotifySlot {
public:
    constexpr NotifySlot() noexcept = default;

    template <UBaseType_t Idx>
    constexpr NotifySlot(NotifyIndex<Idx>) noexcept : index_(Idx) {}

    [[nodiscard]] static constexpr Result<NotifySlot> create(UBaseType_t index) noexcept {
        if (index >= config::kNotifyArrayEntries) {
            return std::unexpected(Error::invalid_arg());
        }
        return NotifySlot{index};
    }

    [[nodiscard]] constexpr UBaseType_t raw() const noexcept { return index_; }

    [[nodiscard]] friend constexpr bool operator==(NotifySlot, NotifySlot) noexcept = default;

private:
    constexpr explicit NotifySlot(UBaseType_t idx) noexcept : index_(idx) {}

    UBaseType_t index_{tskDEFAULT_INDEX_TO_NOTIFY};
};

IDF_CPP_EXPORT enum class NotifyAction : uint8_t {
    NoAction = eNoAction,
    SetBits = eSetBits,
    Increment = eIncrement,
    SetValueWithOverwrite = eSetValueWithOverwrite,
    SetValueWithoutOverwrite = eSetValueWithoutOverwrite,
};

IDF_CPP_EXPORT enum class TaskState : uint8_t {
    Running = eRunning,
    Ready = eReady,
    Blocked = eBlocked,
    Suspended = eSuspended,
    Deleted = eDeleted,
    Invalid = eInvalid,
};

IDF_CPP_EXPORT enum class SchedulerState : uint8_t {
    Suspended = static_cast<uint8_t>(taskSCHEDULER_SUSPENDED),
    NotStarted = static_cast<uint8_t>(taskSCHEDULER_NOT_STARTED),
    Running = static_cast<uint8_t>(taskSCHEDULER_RUNNING),
};

IDF_CPP_EXPORT struct StaticTaskBuffers {
    StackType_t *stack{nullptr};
    StaticTask_t *tcb{nullptr};
};

#if defined(CONFIG_FREERTOS_USE_TRACE_FACILITY) && (CONFIG_FREERTOS_USE_TRACE_FACILITY)
IDF_CPP_EXPORT struct TaskInfo {
    TaskHandle_t handle{nullptr};
    core::zstring_view name{};
    UBaseType_t task_number{0U};
    TaskState state{TaskState::Invalid};
    Priority current_priority{};
    Priority base_priority{};
    configRUN_TIME_COUNTER_TYPE run_time_counter{0U};
    StackType_t *stack_base{nullptr};
    configSTACK_DEPTH_TYPE stack_high_water_mark{0U};
#if defined(configTASKLIST_INCLUDE_COREID) && (configTASKLIST_INCLUDE_COREID == 1)
    CoreId core_id{CoreId::Any};
#endif
};
#endif

/**
 * @brief Non-owning, non-null FreeRTOS task handle view (`sizeof == sizeof(TaskHandle_t)`).
 *
 * Does NOT imply target task lifetime; caller must guarantee the referenced task is not deleted
 * while invoking methods on `TaskRef`.
 */
IDF_CPP_EXPORT class TaskRef {
public:
    TaskRef() = delete("TaskRef is non-null; obtain via this_task::current() or TaskRef::from_raw()");
    TaskRef(std::nullptr_t) = delete("TaskRef cannot be constructed from nullptr");

    TaskRef(const TaskRef &) noexcept = default;
    TaskRef &operator=(const TaskRef &) noexcept = default;

    [[nodiscard]] static Result<TaskRef> from_raw(TaskHandle_t handle) noexcept;

    [[nodiscard]] constexpr TaskHandle_t native_handle() const noexcept { return handle_; }

    [[nodiscard]] core::zstring_view name() const noexcept;
    [[nodiscard]] Priority priority() const noexcept;
    [[nodiscard]] Priority priority_from_isr(core::IsrContext ctx) const noexcept;
    [[nodiscard]] Status set_priority(Priority prio) const noexcept;
    [[nodiscard]] TaskState state() const noexcept;
    [[nodiscard]] CoreId core_id() const noexcept;
    /// Returns minimum free stack bytes ever observed since creation (bytes, not words).
    [[nodiscard]] core::Bytes stack_high_water_mark() const noexcept;
    [[nodiscard]] const StackType_t *stack_start() const noexcept;
    [[nodiscard]] std::optional<StaticTaskBuffers> static_buffers() const noexcept;

    void suspend() const noexcept;
    void resume() const noexcept;
    /// Requests ISR yield via `ctx` when `xTaskResumeFromISR()` returns `pdTRUE`.
    [[nodiscard]] bool resume_from_isr(core::IsrContext ctx) const noexcept;
    /// Returns `Error::invalid_state()` if the target task is not in the Blocked state.
    [[nodiscard]] Status abort_delay() const noexcept;

    /// Returns `Error::invalid_state()` only when `action == SetValueWithoutOverwrite` and a
    /// notification is already pending at the target index.
    [[nodiscard]] Status notify(uint32_t value = 0U,
                                NotifyAction action = NotifyAction::NoAction) const noexcept;
    [[nodiscard]] Status notify(NotifySlot slot, uint32_t value = 0U,
                                NotifyAction action = NotifyAction::NoAction) const noexcept;
    template <UBaseType_t Idx>
    [[nodiscard]] Status notify(NotifyIndex<Idx>, uint32_t value = 0U,
                                NotifyAction action = NotifyAction::NoAction) const noexcept {
        return notify(NotifySlot{NotifyIndex<Idx>{}}, value, action);
    }

    [[nodiscard]] Result<uint32_t> notify_and_query(uint32_t value,
                                                    NotifyAction action) const noexcept;
    [[nodiscard]] Result<uint32_t> notify_and_query(NotifySlot slot, uint32_t value,
                                                    NotifyAction action) const noexcept;
    template <UBaseType_t Idx>
    [[nodiscard]] Result<uint32_t> notify_and_query(NotifyIndex<Idx>, uint32_t value,
                                                    NotifyAction action) const noexcept {
        return notify_and_query(NotifySlot{NotifyIndex<Idx>{}}, value, action);
    }

    void notify_give() const noexcept;
    void notify_give(NotifySlot slot) const noexcept;
    template <UBaseType_t Idx>
    void notify_give(NotifyIndex<Idx>) const noexcept {
        notify_give(NotifySlot{NotifyIndex<Idx>{}});
    }

    [[nodiscard]] Status notify_from_isr(core::IsrContext ctx, uint32_t value = 0U,
                                         NotifyAction action = NotifyAction::NoAction) const noexcept;
    [[nodiscard]] Status notify_from_isr(core::IsrContext ctx, NotifySlot slot,
                                         uint32_t value = 0U,
                                         NotifyAction action = NotifyAction::NoAction) const noexcept;
    template <UBaseType_t Idx>
    [[nodiscard]] Status notify_from_isr(core::IsrContext ctx, NotifyIndex<Idx>,
                                         uint32_t value = 0U,
                                         NotifyAction action = NotifyAction::NoAction) const noexcept {
        return notify_from_isr(ctx, NotifySlot{NotifyIndex<Idx>{}}, value, action);
    }

    [[nodiscard]] Result<uint32_t> notify_and_query_from_isr(core::IsrContext ctx, uint32_t value,
                                                             NotifyAction action) const noexcept;
    [[nodiscard]] Result<uint32_t> notify_and_query_from_isr(core::IsrContext ctx, NotifySlot slot,
                                                             uint32_t value,
                                                             NotifyAction action) const noexcept;
    template <UBaseType_t Idx>
    [[nodiscard]] Result<uint32_t>
    notify_and_query_from_isr(core::IsrContext ctx, NotifyIndex<Idx>, uint32_t value,
                              NotifyAction action) const noexcept {
        return notify_and_query_from_isr(ctx, NotifySlot{NotifyIndex<Idx>{}}, value, action);
    }

    void notify_give_from_isr(core::IsrContext ctx) const noexcept;
    void notify_give_from_isr(core::IsrContext ctx, NotifySlot slot) const noexcept;
    template <UBaseType_t Idx>
    void notify_give_from_isr(core::IsrContext ctx, NotifyIndex<Idx>) const noexcept {
        notify_give_from_isr(ctx, NotifySlot{NotifyIndex<Idx>{}});
    }

    [[nodiscard]] bool clear_notify_state() const noexcept;
    [[nodiscard]] bool clear_notify_state(NotifySlot slot) const noexcept;
    template <UBaseType_t Idx>
    [[nodiscard]] bool clear_notify_state(NotifyIndex<Idx>) const noexcept {
        return clear_notify_state(NotifySlot{NotifyIndex<Idx>{}});
    }

    uint32_t clear_notify_bits(uint32_t bits_to_clear = 0xFFFFFFFFU) const noexcept;
    uint32_t clear_notify_bits(NotifySlot slot,
                               uint32_t bits_to_clear = 0xFFFFFFFFU) const noexcept;
    template <UBaseType_t Idx>
    uint32_t clear_notify_bits(NotifyIndex<Idx>,
                               uint32_t bits_to_clear = 0xFFFFFFFFU) const noexcept {
        return clear_notify_bits(NotifySlot{NotifyIndex<Idx>{}}, bits_to_clear);
    }

    /// Reads TLSP slot `idx` (`< kTlsSlotCount`). Note: index `0` is reserved by ESP-IDF `pthread`.
    [[nodiscard]] Result<void *> tls_pointer(UBaseType_t idx) const noexcept;
    /// Writes TLSP slot `idx` (`< kTlsSlotCount`). Index `0` is reserved by ESP-IDF `pthread`.
    [[nodiscard]] Status set_tls_pointer(UBaseType_t idx, void *val) const noexcept;

#if defined(CONFIG_FREERTOS_TLSP_DELETION_CALLBACKS) && (CONFIG_FREERTOS_TLSP_DELETION_CALLBACKS)
    /// Sets TLSP slot `idx` (`< kTlsSlotCount`) and deletion callback invoked on task deletion.
    [[nodiscard]] Status set_tls_pointer_with_deleter(UBaseType_t idx, void *val,
                                                      TlsDeleteCallbackFunction_t cb) const noexcept;
#endif

#if defined(CONFIG_FREERTOS_USE_TRACE_FACILITY) && (CONFIG_FREERTOS_USE_TRACE_FACILITY)
    [[nodiscard]] TaskInfo info(bool include_hwm = true, bool include_state = true) const noexcept;
#endif

#if defined(configUSE_APPLICATION_TASK_TAG) && (configUSE_APPLICATION_TASK_TAG == 1)
    [[nodiscard]] TaskHookFunction_t application_tag() const noexcept;
    [[nodiscard]] TaskHookFunction_t application_tag_from_isr(core::IsrContext ctx) const noexcept;
    void set_application_tag(TaskHookFunction_t hook) const noexcept;
    [[nodiscard]] BaseType_t call_application_hook(void *param = nullptr) const noexcept;
#endif

    [[nodiscard]] friend constexpr bool operator==(TaskRef, TaskRef) noexcept = default;

private:
    explicit constexpr TaskRef(TaskHandle_t handle) noexcept : handle_(handle) {}

    TaskHandle_t handle_;
};

static_assert(std::is_trivially_copyable_v<TaskRef>, "TaskRef must remain trivially copyable");
static_assert(sizeof(TaskRef) == sizeof(TaskHandle_t),
              "TaskRef must match TaskHandle_t size");

/// Operations scoped to the calling FreeRTOS task.
namespace this_task {

IDF_CPP_EXPORT [[nodiscard]] TaskRef current() noexcept;
IDF_CPP_EXPORT void delay(Timeout timeout) noexcept;
/// Delays until `last_wake + period` and updates `last_wake`; returns `false` if `period <= 0`
/// or the wake deadline was already in the past.
IDF_CPP_EXPORT [[nodiscard]] bool delay_until(TickClock::time_point &last_wake,
                                          TickDuration period) noexcept;
IDF_CPP_EXPORT void yield() noexcept;
IDF_CPP_EXPORT void suspend_self() noexcept;

IDF_CPP_EXPORT [[nodiscard]] Priority priority() noexcept;
IDF_CPP_EXPORT [[nodiscard]] Status set_priority(Priority prio) noexcept;
IDF_CPP_EXPORT [[nodiscard]] core::zstring_view name() noexcept;
IDF_CPP_EXPORT [[nodiscard]] core::Bytes stack_high_water_mark() noexcept;
IDF_CPP_EXPORT [[nodiscard]] CoreId core_id() noexcept;

/// Waits for a notification; returns `Error::timeout()` if `timeout` expires without arrival.
IDF_CPP_EXPORT [[nodiscard]] Result<uint32_t> notify_wait(uint32_t bits_to_clear_on_entry = 0U,
                                                      uint32_t bits_to_clear_on_exit = 0xFFFFFFFFU,
                                                      Timeout timeout = kWaitForever) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Result<uint32_t> notify_wait(NotifySlot slot,
                                                      uint32_t bits_to_clear_on_entry = 0U,
                                                      uint32_t bits_to_clear_on_exit = 0xFFFFFFFFU,
                                                      Timeout timeout = kWaitForever) noexcept;
IDF_CPP_EXPORT template <UBaseType_t Idx>
[[nodiscard]] Result<uint32_t> notify_wait(NotifyIndex<Idx>, uint32_t bits_to_clear_on_entry = 0U,
                                           uint32_t bits_to_clear_on_exit = 0xFFFFFFFFU,
                                           Timeout timeout = kWaitForever) noexcept {
    return notify_wait(NotifySlot{NotifyIndex<Idx>{}}, bits_to_clear_on_entry,
                       bits_to_clear_on_exit, timeout);
}

IDF_CPP_EXPORT [[nodiscard]] uint32_t notify_take(bool clear_count_on_exit = true,
                                              Timeout timeout = kWaitForever) noexcept;
IDF_CPP_EXPORT [[nodiscard]] uint32_t notify_take(NotifySlot slot, bool clear_count_on_exit = true,
                                              Timeout timeout = kWaitForever) noexcept;
IDF_CPP_EXPORT template <UBaseType_t Idx>
[[nodiscard]] uint32_t notify_take(NotifyIndex<Idx>, bool clear_count_on_exit = true,
                                   Timeout timeout = kWaitForever) noexcept {
    return notify_take(NotifySlot{NotifyIndex<Idx>{}}, clear_count_on_exit, timeout);
}

IDF_CPP_EXPORT [[nodiscard]] bool clear_notify_state() noexcept;
IDF_CPP_EXPORT [[nodiscard]] bool clear_notify_state(NotifySlot slot) noexcept;
IDF_CPP_EXPORT template <UBaseType_t Idx>
[[nodiscard]] bool clear_notify_state(NotifyIndex<Idx>) noexcept {
    return clear_notify_state(NotifySlot{NotifyIndex<Idx>{}});
}

IDF_CPP_EXPORT uint32_t clear_notify_bits(uint32_t bits_to_clear = 0xFFFFFFFFU) noexcept;
IDF_CPP_EXPORT uint32_t clear_notify_bits(NotifySlot slot,
                                      uint32_t bits_to_clear = 0xFFFFFFFFU) noexcept;
IDF_CPP_EXPORT template <UBaseType_t Idx>
uint32_t clear_notify_bits(NotifyIndex<Idx>, uint32_t bits_to_clear = 0xFFFFFFFFU) noexcept {
    return clear_notify_bits(NotifySlot{NotifyIndex<Idx>{}}, bits_to_clear);
}

} // namespace this_task

/// Linear-time task lookup by name; returns `std::nullopt` if not found (avoid in hot paths).
IDF_CPP_EXPORT [[nodiscard]] std::optional<TaskRef> find_task(core::zstring_view name) noexcept;
IDF_CPP_EXPORT [[nodiscard]] TaskRef idle_task() noexcept;
IDF_CPP_EXPORT [[nodiscard]] Result<TaskRef> idle_task_for_cpu(CoreId core) noexcept;
IDF_CPP_EXPORT [[nodiscard]] Result<TaskRef> current_task_for_cpu(CoreId core) noexcept;
IDF_CPP_EXPORT [[nodiscard]] SchedulerState scheduler_state() noexcept;
IDF_CPP_EXPORT [[nodiscard]] UBaseType_t task_count() noexcept;
/// Advances tick count by `ticks` after interrupts were suppressed; returns `true` if a yield occurred.
IDF_CPP_EXPORT [[nodiscard]] bool catch_up_ticks(TickType_t ticks) noexcept;

/**
 * @brief RAII scheduler suspension guard (`vTaskSuspendAll()` / `xTaskResumeAll()`).
 *
 * Contracts:
 * - Suspends scheduling on the **calling core only** (NOT an SMP cross-core lock).
 * - Do NOT call blocking FreeRTOS APIs (`delay`, `Queue::send`, `Mutex::lock`) while active.
 */
IDF_CPP_EXPORT class [[nodiscard]] ScopedSchedulerSuspend {
public:
    ScopedSchedulerSuspend() noexcept;
    ScopedSchedulerSuspend(const ScopedSchedulerSuspend &) =
        delete("ScopedSchedulerSuspend cannot be copied");
    ScopedSchedulerSuspend &operator=(const ScopedSchedulerSuspend &) =
        delete("ScopedSchedulerSuspend cannot be copied");
    ScopedSchedulerSuspend(ScopedSchedulerSuspend &&) =
        delete("ScopedSchedulerSuspend must remain scoped on its stack frame");
    ScopedSchedulerSuspend &operator=(ScopedSchedulerSuspend &&) =
        delete("ScopedSchedulerSuspend must remain scoped on its stack frame");

    ~ScopedSchedulerSuspend() noexcept;

    /// Resumes the scheduler early; returns `true` if a context switch was performed.
    bool resume() noexcept;

private:
    bool active_{true};
};

#if defined(CONFIG_FREERTOS_USE_TRACE_FACILITY) && (CONFIG_FREERTOS_USE_TRACE_FACILITY)
/// Populates `out` via `uxTaskGetSystemState()`; returns populated entry count (`0` if `out` is too small).
IDF_CPP_EXPORT [[nodiscard]] std::size_t
system_state(std::span<TaskStatus_t> out,
             configRUN_TIME_COUNTER_TYPE *total_run_time = nullptr) noexcept;
#endif

#if defined(CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS) && (CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS)
IDF_CPP_EXPORT [[nodiscard]] configRUN_TIME_COUNTER_TYPE idle_run_time_counter() noexcept;
IDF_CPP_EXPORT [[nodiscard]] Result<configRUN_TIME_COUNTER_TYPE>
idle_run_time_counter_for_cpu(CoreId core) noexcept;
IDF_CPP_EXPORT [[nodiscard]] configRUN_TIME_COUNTER_TYPE idle_run_time_percent() noexcept;
IDF_CPP_EXPORT [[nodiscard]] Result<configRUN_TIME_COUNTER_TYPE>
idle_run_time_percent_for_cpu(CoreId core) noexcept;
#endif

#if defined(CONFIG_FREERTOS_USE_STATS_FORMATTING_FUNCTIONS) && \
    (CONFIG_FREERTOS_USE_STATS_FORMATTING_FUNCTIONS)
/// Bounds-checked wrapper over `vTaskList()`; requires `buf.size() >= task_count() * 48 + 64`.
IDF_CPP_EXPORT [[nodiscard]] Result<std::size_t> format_task_list(std::span<char> buf) noexcept;
/// Bounds-checked wrapper over `vTaskGetRunTimeStats()`; requires `buf.size() >= task_count() * 48 + 64`.
IDF_CPP_EXPORT [[nodiscard]] Result<std::size_t> format_run_time_stats(std::span<char> buf) noexcept;
#endif

/// Non-owning cooperative stop signal passed to `Task` worker callbacks.
IDF_CPP_EXPORT class StopToken {
public:
    constexpr StopToken() noexcept = default;

    [[nodiscard]] bool stop_requested() const noexcept;
    [[nodiscard]] bool stop_possible() const noexcept;

private:
    friend class Task;
    explicit constexpr StopToken(const std::atomic<bool> *flag) noexcept : flag_(flag) {}

    const std::atomic<bool> *flag_{nullptr};
};

namespace detail {

enum class TaskLifecycle : uint8_t {
    Running = 0U,
    Detached = 1U,
    Finished = 2U,
};

enum class TaskAllocKind : uint8_t {
    Dynamic = 0U,
    WithCaps = 1U,
    Static = 2U,
};

struct TaskControlBlock {
    core::TaskCallback<void(StopToken)> fn{};
    std::atomic<bool> stop_requested{false};
    std::atomic<uint8_t> lifecycle{static_cast<uint8_t>(TaskLifecycle::Running)};
    TaskAllocKind alloc_kind{TaskAllocKind::Dynamic};
    StaticSemaphore_t done_sem_storage{};
    void *done_sem{nullptr};
    TaskHandle_t handle{nullptr};
    std::atomic<bool> storage_in_use{false};
};

void assert_task_storage_idle(const TaskControlBlock &ctrl) noexcept;

} // namespace detail

/// Declaration-order task configuration (stack size in **bytes**, default `2048 B`).
IDF_CPP_EXPORT struct TaskConfig {
    core::zstring_view name{"task"};
    core::Bytes stack_size{2048U};
    Priority priority{};
    CoreId core{CoreId::Any};
};

/// Declaration-order configuration for core-pinned tasks (`is_pinned_core(core)` enforced).
IDF_CPP_EXPORT struct PinnedTaskConfig {
    core::zstring_view name{"task"};
    core::Bytes stack_size{2048U};
    Priority priority{};
    CoreId core{CoreId::Cpu0};
};

/**
 * @brief Pinned static TCB, aligned stack, and cooperative control block for zero-heap `Task::create_static()`.
 *
 * Contracts:
 * - Must remain pinned at its address (`non-copyable`, `non-movable`) until `Task::join()` completes.
 * - Callbacks fitting within `TaskCallback`'s 12 B SBO perform zero heap allocations.
 */
IDF_CPP_EXPORT template <std::size_t StackBytes>
    requires(StackBytes >= config::kMinimalStackSize && (StackBytes % config::kStackAlignment) == 0U)
class StaticTaskStorage {
public:
    static constexpr std::size_t kStackBytes = StackBytes;

    constexpr StaticTaskStorage() noexcept = default;
    StaticTaskStorage(const StaticTaskStorage &) =
        delete("StaticTaskStorage is pinned in memory while referenced by FreeRTOS");
    StaticTaskStorage &operator=(const StaticTaskStorage &) =
        delete("StaticTaskStorage is pinned in memory while referenced by FreeRTOS");
    StaticTaskStorage(StaticTaskStorage &&) =
        delete("StaticTaskStorage cannot be moved after initialization");
    StaticTaskStorage &operator=(StaticTaskStorage &&) =
        delete("StaticTaskStorage cannot be moved after initialization");

    ~StaticTaskStorage() noexcept { detail::assert_task_storage_idle(control_); }

    [[nodiscard]] static constexpr std::size_t stack_bytes() noexcept { return StackBytes; }

private:
    friend class Task;

    StaticTask_t tcb_{};
    alignas(config::kStackAlignment) std::array<StackType_t, StackBytes> stack_{};
    detail::TaskControlBlock control_{};
};

/**
 * @brief Cooperative move-only RAII owner for FreeRTOS tasks (`AUD-002`).
 *
 * Contracts:
 * - Worker unwinds user `fn(stop)` completely before transitioning `Running -> Finished` and
 *   suspending itself; `join()` awaits completion and verifies sibling-core exit before deletion.
 * - Destructor calls `request_stop()` and `join()` if still joinable.
 * - `detach()` is supported ONLY on dynamic tasks created via `create()` (returns
 *   `Error::not_supported()` on `WithCaps` and `Static` tasks).
 */
IDF_CPP_EXPORT class [[nodiscard]] Task {
public:
    Task() noexcept = default;
    Task(const Task &) = delete("Task is move-only; pass TaskRef via ref() for non-owning access");
    Task &operator=(const Task &) =
        delete("Task is move-only; pass TaskRef via ref() for non-owning access");

    Task(Task &&other) noexcept;
    Task &operator=(Task &&other) noexcept;
    ~Task() noexcept;

    [[nodiscard]] static Result<Task>
    create(const TaskConfig &cfg, core::TaskCallback<void(StopToken)> fn) noexcept;

    [[nodiscard]] static Result<Task>
    create_with_caps(const TaskConfig &cfg, UBaseType_t memory_caps,
                     core::TaskCallback<void(StopToken)> fn) noexcept;

    template <std::size_t StackBytes>
    [[nodiscard]] static Result<Task>
    create_static(const TaskConfig &cfg, StaticTaskStorage<StackBytes> &storage,
                  core::TaskCallback<void(StopToken)> fn) noexcept {
        return create_static_raw(cfg, storage.stack_.data(), StackBytes, &storage.tcb_,
                                 &storage.control_, std::move(fn));
    }

    template <std::size_t StackBytes>
    static Result<Task> create_static(const TaskConfig &, StaticTaskStorage<StackBytes> &&,
                                      core::TaskCallback<void(StopToken)>) =
        delete("StaticTaskStorage must outlive the Task; pass a persistent lvalue");

    /// Spawns a fire-and-forget dynamic task that self-deletes cleanly upon callback return.
    [[nodiscard]] static Status spawn_detached(const TaskConfig &cfg,
                                               core::TaskCallback<void()> fn) noexcept;

    void request_stop() noexcept;
    [[nodiscard]] Status join() noexcept;
    /// Detaches a dynamic task; returns `Error::not_supported()` for `WithCaps` or `Static` tasks.
    [[nodiscard]] Status detach() noexcept;

    [[nodiscard]] Result<TaskRef> ref() const noexcept;
    [[nodiscard]] bool is_joinable() const noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    explicit Task(detail::TaskControlBlock *ctrl) noexcept;

    [[nodiscard]] static Result<Task>
    create_static_raw(const TaskConfig &cfg, StackType_t *stack, std::size_t stack_bytes,
                      StaticTask_t *tcb, detail::TaskControlBlock *ctrl,
                      core::TaskCallback<void(StopToken)> fn) noexcept;

    detail::TaskControlBlock *ctrl_{nullptr};
};

/// Cooperative move-only RAII task enforcing `is_pinned_core(cfg.core)` at creation.
IDF_CPP_EXPORT class [[nodiscard]] PinnedTask {
public:
    PinnedTask() noexcept = default;
    PinnedTask(const PinnedTask &) =
        delete("PinnedTask is move-only; pass TaskRef via ref() for non-owning access");
    PinnedTask &operator=(const PinnedTask &) =
        delete("PinnedTask is move-only; pass TaskRef via ref() for non-owning access");

    PinnedTask(PinnedTask &&other) noexcept = default;
    PinnedTask &operator=(PinnedTask &&other) noexcept = default;
    ~PinnedTask() noexcept = default;

    [[nodiscard]] static Result<PinnedTask>
    create(const PinnedTaskConfig &cfg, core::TaskCallback<void(StopToken)> fn) noexcept;

    [[nodiscard]] static Result<PinnedTask>
    create_with_caps(const PinnedTaskConfig &cfg, UBaseType_t memory_caps,
                     core::TaskCallback<void(StopToken)> fn) noexcept;

    template <std::size_t StackBytes>
    [[nodiscard]] static Result<PinnedTask>
    create_static(const PinnedTaskConfig &cfg, StaticTaskStorage<StackBytes> &storage,
                  core::TaskCallback<void(StopToken)> fn) noexcept {
        if (!is_pinned_core(cfg.core)) {
            return std::unexpected(Error::invalid_arg());
        }
        const TaskConfig raw_cfg{
            .name = cfg.name,
            .stack_size = cfg.stack_size,
            .priority = cfg.priority,
            .core = cfg.core,
        };
        auto res = Task::create_static(raw_cfg, storage, std::move(fn));
        if (!res.has_value()) {
            return std::unexpected(res.error());
        }
        return PinnedTask{std::move(*res)};
    }

    template <std::size_t StackBytes>
    static Result<PinnedTask> create_static(const PinnedTaskConfig &,
                                            StaticTaskStorage<StackBytes> &&,
                                            core::TaskCallback<void(StopToken)>) =
        delete("StaticTaskStorage must outlive the PinnedTask; pass a persistent lvalue");

    [[nodiscard]] static Status spawn_detached(const PinnedTaskConfig &cfg,
                                               core::TaskCallback<void()> fn) noexcept;

    void request_stop() noexcept;
    [[nodiscard]] Status join() noexcept;
    [[nodiscard]] Status detach() noexcept;

    [[nodiscard]] Result<TaskRef> ref() const noexcept;
    [[nodiscard]] bool is_joinable() const noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    explicit PinnedTask(Task inner) noexcept;

    Task task_{};
};

} // namespace idf_cpp::rtos
