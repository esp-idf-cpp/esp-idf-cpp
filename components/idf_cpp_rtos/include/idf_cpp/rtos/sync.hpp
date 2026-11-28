#pragma once

/**
 * @file sync.hpp
 * @brief Pinned static storage, owner-safe `LockGuard`, mutexes, binary/counting semaphores,
 *        and SMP spinlock critical-section guards.
 *
 * Verification Status: Contract-Verified [Mode B+]
 *
 * Contracts:
 * - `Mutex` and `RecursiveMutex` exclude ISR calls (`= delete`) and QueueSet membership at
 *   compile time (`AUD-003` / `semphr.h:647,771`).
 * - `BinarySemaphore` and `CountingSemaphore` support task + `IDF_CPP_IRAM_ATTR` ISR methods (in `.cpp`)
 *   and `QueueSetMember` via `raw_queue_set_member()`.
 * - `Spinlock` initializes `portMUX_TYPE` with `portMUX_INITIALIZER_UNLOCKED` (never `{}`).
 */

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <utility>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "idf_cpp/core/callback_and_isr.hpp"
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/rtos/task.hpp"
#include "idf_cpp/rtos/time.hpp"

namespace idf_cpp::rtos {

class Mutex;
class RecursiveMutex;

/**
 * @brief Pinned (non-copyable, non-movable) static FreeRTOS semaphore/mutex control block (`AUD-007`).
 *
 * Must remain at a fixed address from `create_static()` until the owning primitive is destroyed.
 */
IDF_CPP_EXPORT class StaticSemaphoreStorage {
public:
    constexpr StaticSemaphoreStorage() noexcept = default;
    StaticSemaphoreStorage(const StaticSemaphoreStorage &) =
        delete("StaticSemaphoreStorage is pinned in memory while referenced by FreeRTOS");
    StaticSemaphoreStorage &operator=(const StaticSemaphoreStorage &) =
        delete("StaticSemaphoreStorage is pinned in memory while referenced by FreeRTOS");
    StaticSemaphoreStorage(StaticSemaphoreStorage &&) =
        delete("StaticSemaphoreStorage cannot be moved after initialization");
    StaticSemaphoreStorage &operator=(StaticSemaphoreStorage &&) =
        delete("StaticSemaphoreStorage cannot be moved after initialization");
    ~StaticSemaphoreStorage() noexcept = default;

private:
    friend class Mutex;
    friend class RecursiveMutex;
    friend class BinarySemaphore;
    friend class CountingSemaphore;

    StaticSemaphore_t storage_{};
};

/**
 * @brief Move-only RAII lock guard propagating `unlock()` errors when unlocked explicitly.
 *
 * Destructor performs best-effort `unlock()` when still held; call `unlock()` explicitly to
 * inspect non-owner or invalid-state errors.
 */
IDF_CPP_EXPORT template <typename Lockable>
class [[nodiscard]] LockGuard {
public:
    constexpr LockGuard() noexcept = default;
    LockGuard(const LockGuard &) = delete("LockGuard owns exclusive lock ownership");
    LockGuard &operator=(const LockGuard &) = delete("LockGuard owns exclusive lock ownership");

    LockGuard(LockGuard &&other) noexcept
        : lock_(std::exchange(other.lock_, nullptr)),
          owns_(std::exchange(other.owns_, false)) {}

    LockGuard &operator=(LockGuard &&other) noexcept {
        if (this != &other) {
            if (owns_ && lock_ != nullptr) {
                (void)lock_->unlock();
            }
            lock_ = std::exchange(other.lock_, nullptr);
            owns_ = std::exchange(other.owns_, false);
        }
        return *this;
    }

    ~LockGuard() noexcept {
        if (owns_ && lock_ != nullptr) {
            (void)lock_->unlock();
        }
    }

    [[nodiscard]] Status unlock() noexcept {
        if (!owns_ || lock_ == nullptr) {
            return std::unexpected(Error::invalid_state());
        }
        Status st = lock_->unlock();
        if (st.has_value()) {
            owns_ = false;
            lock_ = nullptr;
        }
        return st;
    }

    [[nodiscard]] Lockable *release() noexcept {
        owns_ = false;
        return std::exchange(lock_, nullptr);
    }

    [[nodiscard]] bool owns_lock() const noexcept { return owns_; }
    [[nodiscard]] explicit operator bool() const noexcept { return owns_; }

private:
    friend class Mutex;
    friend class RecursiveMutex;

    struct AdoptLockTag {};
    explicit LockGuard(Lockable &lock, AdoptLockTag) noexcept : lock_(&lock), owns_(true) {}

    Lockable *lock_{nullptr};
    bool owns_{false};
};

/**
 * @brief Non-recursive FreeRTOS priority-inheritance mutex (task context only).
 *
 * Contracts:
 * - Must be unlocked by the acquiring task (`Error::invalid_state()` or configASSERT on mismatch).
 * - Cannot be used from ISRs or added to a `QueueSet` (enforced at compile time).
 */
IDF_CPP_EXPORT class [[nodiscard]] Mutex {
public:
    Mutex() noexcept = default;
    Mutex(const Mutex &) = delete("Mutex is move-only; pass references across tasks");
    Mutex &operator=(const Mutex &) = delete("Mutex is move-only; pass references across tasks");

    Mutex(Mutex &&other) noexcept;
    Mutex &operator=(Mutex &&other) noexcept;
    ~Mutex() noexcept;

    [[nodiscard]] static Result<Mutex> create() noexcept;
    [[nodiscard]] static Result<Mutex> create_with_caps(UBaseType_t memory_caps) noexcept;
    [[nodiscard]] static Result<Mutex> create_static(StaticSemaphoreStorage &storage) noexcept;
    static Result<Mutex> create_static(StaticSemaphoreStorage &&) =
        delete("StaticSemaphoreStorage must outlive the Mutex; pass a persistent lvalue");

    [[nodiscard]] Result<LockGuard<Mutex>> acquire(Timeout timeout = kWaitForever) noexcept {
        IDF_CPP_RETURN_IF_ERROR(lock(timeout));
        return LockGuard<Mutex>{*this, typename LockGuard<Mutex>::AdoptLockTag{}};
    }

    [[nodiscard]] Result<LockGuard<Mutex>> try_acquire() noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        if (!try_lock()) {
            return std::unexpected(Error::timeout());
        }
        return LockGuard<Mutex>{*this, typename LockGuard<Mutex>::AdoptLockTag{}};
    }

    [[nodiscard]] Status lock(Timeout timeout = kWaitForever) noexcept;
    [[nodiscard]] bool try_lock() noexcept;
    [[nodiscard]] Status unlock() noexcept;

    Status acquire(core::IsrContext) =
        delete("Mutex cannot be locked from an ISR; use BinarySemaphore or Spinlock");
    Status try_acquire(core::IsrContext) =
        delete("Mutex cannot be locked from an ISR; use BinarySemaphore or Spinlock");
    Status lock(core::IsrContext) =
        delete("Mutex cannot be locked from an ISR; use BinarySemaphore or Spinlock");
    bool try_lock(core::IsrContext) =
        delete("Mutex cannot be locked from an ISR; use BinarySemaphore or Spinlock");
    Status unlock(core::IsrContext) = delete("Mutex cannot be unlocked from an ISR");

    [[nodiscard]] std::optional<TaskRef> holder() const noexcept;
    [[nodiscard]] std::optional<TaskRef> holder_from_isr(core::IsrContext ctx) const noexcept;
    [[nodiscard]] bool is_held_by_current_task() const noexcept;
    [[nodiscard]] StaticSemaphore_t *static_buffer() const noexcept;
    [[nodiscard]] SemaphoreHandle_t native_handle() const noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    Mutex(SemaphoreHandle_t handle, bool delete_with_caps) noexcept;

    SemaphoreHandle_t handle_{nullptr};
    bool delete_with_caps_{false};
};

/**
 * @brief Recursive FreeRTOS priority-inheritance mutex (task context only).
 *
 * Each successful `lock()` / `try_lock()` increments ownership depth and requires a matching
 * `unlock()`. Cannot be used from ISRs or added to a `QueueSet`.
 */
IDF_CPP_EXPORT class [[nodiscard]] RecursiveMutex {
public:
    RecursiveMutex() noexcept = default;
    RecursiveMutex(const RecursiveMutex &) =
        delete("RecursiveMutex is move-only; pass references across tasks");
    RecursiveMutex &operator=(const RecursiveMutex &) =
        delete("RecursiveMutex is move-only; pass references across tasks");

    RecursiveMutex(RecursiveMutex &&other) noexcept;
    RecursiveMutex &operator=(RecursiveMutex &&other) noexcept;
    ~RecursiveMutex() noexcept;

    [[nodiscard]] static Result<RecursiveMutex> create() noexcept;
    [[nodiscard]] static Result<RecursiveMutex> create_with_caps(UBaseType_t memory_caps) noexcept;
    [[nodiscard]] static Result<RecursiveMutex>
    create_static(StaticSemaphoreStorage &storage) noexcept;
    static Result<RecursiveMutex> create_static(StaticSemaphoreStorage &&) =
        delete("StaticSemaphoreStorage must outlive the RecursiveMutex; pass a persistent lvalue");

    [[nodiscard]] Result<LockGuard<RecursiveMutex>>
    acquire(Timeout timeout = kWaitForever) noexcept {
        IDF_CPP_RETURN_IF_ERROR(lock(timeout));
        return LockGuard<RecursiveMutex>{*this, typename LockGuard<RecursiveMutex>::AdoptLockTag{}};
    }

    [[nodiscard]] Result<LockGuard<RecursiveMutex>> try_acquire() noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        if (!try_lock()) {
            return std::unexpected(Error::timeout());
        }
        return LockGuard<RecursiveMutex>{*this, typename LockGuard<RecursiveMutex>::AdoptLockTag{}};
    }

    [[nodiscard]] Status lock(Timeout timeout = kWaitForever) noexcept;
    [[nodiscard]] bool try_lock() noexcept;
    [[nodiscard]] Status unlock() noexcept;

    Status acquire(core::IsrContext) =
        delete("RecursiveMutex cannot be locked from an ISR; use BinarySemaphore or Spinlock");
    Status try_acquire(core::IsrContext) =
        delete("RecursiveMutex cannot be locked from an ISR; use BinarySemaphore or Spinlock");
    Status lock(core::IsrContext) =
        delete("RecursiveMutex cannot be locked from an ISR; use BinarySemaphore or Spinlock");
    bool try_lock(core::IsrContext) =
        delete("RecursiveMutex cannot be locked from an ISR; use BinarySemaphore or Spinlock");
    Status unlock(core::IsrContext) = delete("RecursiveMutex cannot be unlocked from an ISR");

    [[nodiscard]] std::optional<TaskRef> holder() const noexcept;
    [[nodiscard]] std::optional<TaskRef> holder_from_isr(core::IsrContext ctx) const noexcept;
    [[nodiscard]] bool is_held_by_current_task() const noexcept;
    [[nodiscard]] StaticSemaphore_t *static_buffer() const noexcept;
    [[nodiscard]] SemaphoreHandle_t native_handle() const noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    RecursiveMutex(SemaphoreHandle_t handle, bool delete_with_caps) noexcept;

    SemaphoreHandle_t handle_{nullptr};
    bool delete_with_caps_{false};
};

/**
 * @brief FreeRTOS binary semaphore for task/ISR synchronization (no priority inheritance).
 *
 * Uses `xSemaphoreCreateBinary*` (never deprecated `vSemaphoreCreateBinary`) and optionally
 * pre-signals when `initially_signaled == true`. ISR methods carry `IDF_CPP_IRAM_ATTR` in `.cpp`.
 */
IDF_CPP_EXPORT class [[nodiscard]] BinarySemaphore {
public:
    BinarySemaphore() noexcept = default;
    BinarySemaphore(const BinarySemaphore &) =
        delete("BinarySemaphore is move-only; pass references across tasks");
    BinarySemaphore &operator=(const BinarySemaphore &) =
        delete("BinarySemaphore is move-only; pass references across tasks");

    BinarySemaphore(BinarySemaphore &&other) noexcept;
    BinarySemaphore &operator=(BinarySemaphore &&other) noexcept;
    ~BinarySemaphore() noexcept;

    [[nodiscard]] static Result<BinarySemaphore> create(bool initially_signaled = false) noexcept;
    [[nodiscard]] static Result<BinarySemaphore>
    create_with_caps(UBaseType_t memory_caps, bool initially_signaled = false) noexcept;
    [[nodiscard]] static Result<BinarySemaphore>
    create_static(StaticSemaphoreStorage &storage, bool initially_signaled = false) noexcept;
    static Result<BinarySemaphore> create_static(StaticSemaphoreStorage &&, bool = false) =
        delete("StaticSemaphoreStorage must outlive the BinarySemaphore; pass a persistent lvalue");

    [[nodiscard]] Status take(Timeout timeout = kWaitForever) noexcept;
    [[nodiscard]] bool try_take() noexcept;
    [[nodiscard]] Status give() noexcept;
    [[nodiscard]] UBaseType_t count() const noexcept;

    [[nodiscard]] Status give_from_isr(core::IsrContext ctx) noexcept;
    /// Returns `true` if transitioned from empty to signaled, `false` if already signaled or invalid.
    [[nodiscard]] bool signal_from_isr(core::IsrContext ctx) noexcept;
    [[nodiscard]] bool try_take_from_isr(core::IsrContext ctx) noexcept;
    [[nodiscard]] UBaseType_t count_from_isr(core::IsrContext ctx) const noexcept;

    [[nodiscard]] StaticSemaphore_t *static_buffer() const noexcept;
    [[nodiscard]] SemaphoreHandle_t native_handle() const noexcept;
    [[nodiscard]] QueueSetMemberHandle_t raw_queue_set_member() const noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    BinarySemaphore(SemaphoreHandle_t handle, bool delete_with_caps) noexcept;

    SemaphoreHandle_t handle_{nullptr};
    bool delete_with_caps_{false};
};

/**
 * @brief FreeRTOS counting semaphore for bounded resource pools and event counting.
 *
 * `create*` rejects `max_count == 0` or `initial_count > max_count` with `Error::invalid_arg()`.
 * ISR methods carry `IDF_CPP_IRAM_ATTR` in `.cpp`.
 */
IDF_CPP_EXPORT class [[nodiscard]] CountingSemaphore {
public:
    CountingSemaphore() noexcept = default;
    CountingSemaphore(const CountingSemaphore &) =
        delete("CountingSemaphore is move-only; pass references across tasks");
    CountingSemaphore &operator=(const CountingSemaphore &) =
        delete("CountingSemaphore is move-only; pass references across tasks");

    CountingSemaphore(CountingSemaphore &&other) noexcept;
    CountingSemaphore &operator=(CountingSemaphore &&other) noexcept;
    ~CountingSemaphore() noexcept;

    [[nodiscard]] static Result<CountingSemaphore> create(UBaseType_t max_count,
                                                          UBaseType_t initial_count = 0U) noexcept;
    [[nodiscard]] static Result<CountingSemaphore>
    create_with_caps(UBaseType_t max_count, UBaseType_t initial_count,
                     UBaseType_t memory_caps) noexcept;
    [[nodiscard]] static Result<CountingSemaphore>
    create_static(StaticSemaphoreStorage &storage, UBaseType_t max_count,
                  UBaseType_t initial_count = 0U) noexcept;
    static Result<CountingSemaphore> create_static(StaticSemaphoreStorage &&, UBaseType_t,
                                                   UBaseType_t = 0U) =
        delete("StaticSemaphoreStorage must outlive the CountingSemaphore; pass a persistent lvalue");

    [[nodiscard]] Status take(Timeout timeout = kWaitForever) noexcept;
    [[nodiscard]] bool try_take() noexcept;
    [[nodiscard]] Status give() noexcept;
    [[nodiscard]] UBaseType_t count() const noexcept;

    [[nodiscard]] Status give_from_isr(core::IsrContext ctx) noexcept;
    [[nodiscard]] bool signal_from_isr(core::IsrContext ctx) noexcept;
    [[nodiscard]] bool try_take_from_isr(core::IsrContext ctx) noexcept;
    [[nodiscard]] UBaseType_t count_from_isr(core::IsrContext ctx) const noexcept;

    [[nodiscard]] StaticSemaphore_t *static_buffer() const noexcept;
    [[nodiscard]] SemaphoreHandle_t native_handle() const noexcept;
    [[nodiscard]] QueueSetMemberHandle_t raw_queue_set_member() const noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    CountingSemaphore(SemaphoreHandle_t handle, bool delete_with_caps) noexcept;

    SemaphoreHandle_t handle_{nullptr};
    bool delete_with_caps_{false};
};

/**
 * @brief Pinned ESP-IDF SMP spinlock (`portMUX_TYPE`) for short interrupt-disabled critical sections.
 *
 * Contracts:
 * - Always initialized with `portMUX_INITIALIZER_UNLOCKED` (owner = `SPINLOCK_FREE`), never `{}`.
 * - Must remain pinned at a fixed DRAM address while locked; copy and move are deleted.
 * - `enter(IsrContext)` / `exit(IsrContext)` / `try_enter(IsrContext)` carry `IDF_CPP_IRAM_ATTR` in `.cpp`.
 * - Never call blocking FreeRTOS functions or Flash-resident code while inside a critical section.
 */
IDF_CPP_EXPORT class Spinlock {
public:
    constexpr Spinlock() noexcept = default;
    Spinlock(const Spinlock &) = delete("Spinlock cannot be copied");
    Spinlock &operator=(const Spinlock &) = delete("Spinlock cannot be copied");
    Spinlock(Spinlock &&) = delete("Spinlock must remain pinned in DRAM");
    Spinlock &operator=(Spinlock &&) = delete("Spinlock must remain pinned in DRAM");
    ~Spinlock() noexcept = default;

    void enter() noexcept;
    void exit() noexcept;
    [[nodiscard]] bool try_enter(int32_t timeout_cycles = portMUX_TRY_LOCK) noexcept;

    void enter(core::IsrContext ctx) noexcept;
    void exit(core::IsrContext ctx) noexcept;
    [[nodiscard]] bool try_enter(core::IsrContext ctx,
                                 int32_t timeout_cycles = portMUX_TRY_LOCK) noexcept;

    [[nodiscard]] portMUX_TYPE *native_handle() noexcept;

private:
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
};

/// Non-copyable, non-movable RAII task-context critical section guard over `Spinlock`.
IDF_CPP_EXPORT class [[nodiscard]] ScopedCritical {
public:
    explicit ScopedCritical(Spinlock &lock) noexcept;
    ScopedCritical(const ScopedCritical &) = delete("ScopedCritical cannot be copied");
    ScopedCritical &operator=(const ScopedCritical &) = delete("ScopedCritical cannot be copied");
    ScopedCritical(ScopedCritical &&) =
        delete("ScopedCritical must remain strictly scoped on its stack frame");
    ScopedCritical &operator=(ScopedCritical &&) =
        delete("ScopedCritical must remain strictly scoped on its stack frame");
    ~ScopedCritical() noexcept;

private:
    Spinlock &lock_;
};

/// Non-copyable, non-movable RAII ISR-context critical section guard over `Spinlock` (`IDF_CPP_IRAM_ATTR` in `.cpp`).
IDF_CPP_EXPORT class [[nodiscard]] ScopedIsrCritical {
public:
    ScopedIsrCritical(Spinlock &lock, core::IsrContext ctx) noexcept;
    ScopedIsrCritical(const ScopedIsrCritical &) = delete("ScopedIsrCritical cannot be copied");
    ScopedIsrCritical &operator=(const ScopedIsrCritical &) =
        delete("ScopedIsrCritical cannot be copied");
    ScopedIsrCritical(ScopedIsrCritical &&) =
        delete("ScopedIsrCritical must remain strictly scoped on its stack frame");
    ScopedIsrCritical &operator=(ScopedIsrCritical &&) =
        delete("ScopedIsrCritical must remain strictly scoped on its stack frame");
    ~ScopedIsrCritical() noexcept;

private:
    Spinlock &lock_;
    core::IsrContext ctx_;
};

} // namespace idf_cpp::rtos
