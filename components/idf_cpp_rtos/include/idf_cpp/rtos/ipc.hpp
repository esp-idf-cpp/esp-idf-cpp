#pragma once

/**
 * @file ipc.hpp
 * @brief Cross-core IPC (`esp_ipc`, `esp_ipc_isr`), serialized `SharedStack`, and per-CPU FreeRTOS hooks.
 *
 * Verification Status: Contract-Verified [Mode B+]
 *
 * Contracts:
 * - Level 1 independent sibling: depends on `task.hpp` only (zero `sync.hpp` edge, `AUD-001`).
 * - Excludes private `esp_ipc_call_nonblocking` (`esp_private/esp_ipc.h`).
 * - `IpcCall` and `IpcIsr` return `Error::not_supported()` on unicore targets (`esp32s2`).
 * - `SharedStack::run()` serializes ALL calls via one process-wide internal static mutex in
 *   `src/ipc.cpp` because `xtensa_shared_stack_env` (`jmp_buf`) is a single global (`AUD-001`).
 * - `IdleHookGuard` and `TickHookGuard` bind to a specific `CoreId` and always deregister via
 *   `*_for_cpu` so sibling-core hooks are never clobbered (`AUD-008`).
 */

#include <cstddef>
#include <span>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "esp_expression_with_stack.h"
#include "esp_freertos_hooks.h"
#include "esp_ipc.h"     // IWYU pragma: keep
#include "esp_ipc_isr.h" // IWYU pragma: keep
#include "idf_cpp/core/callback_and_isr.hpp"
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/traits_and_units.hpp"
#include "idf_cpp/rtos/task.hpp"
#include "sdkconfig.h" // IWYU pragma: keep

namespace idf_cpp::rtos {

#if defined(CONFIG_ESP_IPC_ENABLE) && (CONFIG_ESP_IPC_ENABLE)
IDF_CPP_EXPORT inline constexpr bool kHasIpc = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasIpc = false;
#endif

#if defined(CONFIG_ESP_IPC_ISR_ENABLE) && (CONFIG_ESP_IPC_ISR_ENABLE)
IDF_CPP_EXPORT inline constexpr bool kHasIpcIsr = true;
#else
IDF_CPP_EXPORT inline constexpr bool kHasIpcIsr = false;
#endif

IDF_CPP_EXPORT inline constexpr core::Bytes kMinSharedStackSize{
    static_cast<std::size_t>(CONFIG_ESP_MINIMAL_SHARED_STACK_SIZE)};

/**
 * @brief Task-context Inter-Processor Call (`esp_ipc.h`).
 *
 * Callbacks run in the target core's high-priority IPC task and MUST NOT block or yield.
 * Returns `Error::not_supported()` when `!kHasIpc` (`esp32s2` / unicore), `Error::invalid_arg()`
 * on invalid target core or null callback, and `Error::invalid_state()` before scheduler start.
 */
IDF_CPP_EXPORT struct IpcCall {
    using IpcFn = void (*)(void *);

    /// Synchronous blocking IPC call; safe for stack-capturing lambdas.
    [[nodiscard]] static Status run_blocking(CoreId target,
                                             core::FunctionRef<void()> fn) noexcept;

    /// Non-blocking-completion IPC dispatch (blocks until target starts `fn`); rejects lambdas
    /// to prevent stack UAF (`arg` must outlive callback completion).
    [[nodiscard]] static Status dispatch(CoreId target, IpcFn fn, void *arg = nullptr) noexcept;
    static Status dispatch(CoreId, std::nullptr_t, void * = nullptr) =
        delete("IpcCall::dispatch requires a non-null function pointer");
};

/**
 * @brief High-priority interrupt Inter-Processor Call (`esp_ipc_isr.h`).
 *
 * `AsmIsrFn` is defined unconditionally so signatures compile across both dual-core (`esp32`,
 * `esp32s3`) and unicore (`esp32s2`, returning `Error::not_supported()`).
 */
IDF_CPP_EXPORT struct IpcIsr {
    using AsmIsrFn = void (*)(void *);

    /**
     * @brief Explicit assembly callback descriptor for Xtensa High-Priority Interrupt IPC.
     *
     * @warning On Xtensa (`esp32`, `esp32s3`), `entry` MUST be a 4-byte-aligned `.iram1` assembly
     *          routine invoked via `CALLX0` with register windowing disabled (`entry`/`retw` and
     *          C calls forbidden; may modify ONLY `a2` [`arg`], `a3`, and `a4`).
     */
    struct AsmIsrEntry {
        AsmIsrFn entry{nullptr};
    };

    /// Triggers assembly ISR callback on sibling CPU and waits until execution starts.
    [[nodiscard]] static Status call(AsmIsrEntry fn, void *arg = nullptr) noexcept;
    /// Triggers assembly ISR callback on sibling CPU and busy-waits until completion.
    [[nodiscard]] static Status call_blocking(AsmIsrEntry fn, void *arg = nullptr) noexcept;

    /// RAII sibling-CPU stall guard (`esp_ipc_isr_stall_other_cpu` / `release_other_cpu`); no-op
    /// when `!kHasIpcIsr`. Caller must avoid deadlocking on spinlocks held by the stalled core.
    class [[nodiscard]] ScopedOtherCpuStall {
    public:
        ScopedOtherCpuStall() noexcept;
        ScopedOtherCpuStall(const ScopedOtherCpuStall &) =
            delete("ScopedOtherCpuStall cannot be copied");
        ScopedOtherCpuStall &operator=(const ScopedOtherCpuStall &) =
            delete("ScopedOtherCpuStall cannot be copied");
        ScopedOtherCpuStall(ScopedOtherCpuStall &&) =
            delete("ScopedOtherCpuStall must remain strictly scoped on its stack frame");
        ScopedOtherCpuStall &operator=(ScopedOtherCpuStall &&) =
            delete("ScopedOtherCpuStall must remain strictly scoped on its stack frame");
        ~ScopedOtherCpuStall() noexcept;
    };

    static void stall_pause() noexcept;
    static void stall_resume() noexcept;
    /// Non-recoverable stall abort strictly for panic handlers.
    static void stall_abort() noexcept;
};

/**
 * @brief Move-only RAII wrapper over `esp_execute_shared_stack_function()` (`AUD-001`).
 *
 * Contracts:
 * - `create(stack)` requires `stack.data() != nullptr`, `stack.size() >= kMinSharedStackSize.raw()`
 *   (`CONFIG_ESP_MINIMAL_SHARED_STACK_SIZE`, typically `2048 B` — NOT `configMINIMAL_STACK_SIZE`),
 *   and `portBYTE_ALIGNMENT` (`16 B`) base + size alignment (`Error::invalid_arg()` / `Error::invalid_size()`).
 * - `run()` serializes ALL instances via one process-wide internal static mutex in `src/ipc.cpp`
 *   (protecting global `xtensa_shared_stack_env`). Never invoke recursively inside `fn`.
 * - Inside `fn`: NO TLS access, NO `vTaskDelete(nullptr)`, backtraces are invalid, and Espressif
 *   marks `esp_execute_shared_stack_function` for potential future deprecation.
 */
IDF_CPP_EXPORT class [[nodiscard]] SharedStack {
public:
    using SharedStackFn = shared_stack_function;

    SharedStack() noexcept = default;
    SharedStack(const SharedStack &) = delete("SharedStack owns exclusive access to stack span");
    SharedStack &operator=(const SharedStack &) =
        delete("SharedStack owns exclusive access to stack span");

    SharedStack(SharedStack &&other) noexcept;
    SharedStack &operator=(SharedStack &&other) noexcept;
    ~SharedStack() noexcept = default;

    [[nodiscard]] static Result<SharedStack> create(std::span<StackType_t> stack) noexcept;

    [[nodiscard]] Status run(SharedStackFn fn) noexcept;
    Status run(std::nullptr_t) = delete("SharedStack::run requires a non-null callback");

    [[nodiscard]] std::span<StackType_t> buffer() const noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    explicit SharedStack(std::span<StackType_t> stack) noexcept;

    std::span<StackType_t> stack_{};
};

IDF_CPP_EXPORT using IdleCallbackFn = esp_freertos_idle_cb_t;
IDF_CPP_EXPORT using TickCallbackFn = esp_freertos_tick_cb_t;

/**
 * @brief Move-only RAII guard for per-CPU FreeRTOS idle hooks (`esp_freertos_hooks.h`, `AUD-008`).
 *
 * Contracts:
 * - Idle callbacks MUST NEVER block; return `true` to run once per interrupt/tick or `false` to
 *   run repeatedly.
 * - Captures `CoreId` at creation and deregisters via `esp_deregister_freertos_idle_hook_for_cpu()`
 *   so sibling-core hooks remain untouched.
 * - Same-core duplicate registrations are not reference-counted: destroying one guard removes all
 *   matching `(cb, core)` slots on that core.
 */
IDF_CPP_EXPORT class [[nodiscard]] IdleHookGuard {
public:
    IdleHookGuard() noexcept = default;
    IdleHookGuard(const IdleHookGuard &) = delete("IdleHookGuard is move-only");
    IdleHookGuard &operator=(const IdleHookGuard &) = delete("IdleHookGuard is move-only");

    IdleHookGuard(IdleHookGuard &&other) noexcept;
    IdleHookGuard &operator=(IdleHookGuard &&other) noexcept;
    ~IdleHookGuard() noexcept;

    [[nodiscard]] static Result<IdleHookGuard> create(IdleCallbackFn cb) noexcept;
    [[nodiscard]] static Result<IdleHookGuard> create_for_cpu(IdleCallbackFn cb,
                                                              CoreId core) noexcept;
    static Result<IdleHookGuard> create(std::nullptr_t) =
        delete("IdleHookGuard requires a non-null callback");
    static Result<IdleHookGuard> create_for_cpu(std::nullptr_t, CoreId) =
        delete("IdleHookGuard requires a non-null callback");

    void unregister() noexcept;
    [[nodiscard]] IdleCallbackFn release() noexcept;
    [[nodiscard]] CoreId core() const noexcept;
    [[nodiscard]] bool is_registered() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    IdleHookGuard(IdleCallbackFn cb, CoreId core) noexcept;

    IdleCallbackFn cb_{nullptr};
    CoreId core_{CoreId::Any};
};

/**
 * @brief Move-only RAII guard for per-CPU FreeRTOS tick hooks (`esp_freertos_hooks.h`, `AUD-008`).
 *
 * Contracts:
 * - `TickCallbackFn` runs inside the tick ISR and MUST be `IDF_CPP_IRAM_ATTR` and non-blocking.
 * - Captures `CoreId` at creation and deregisters via `esp_deregister_freertos_tick_hook_for_cpu()`.
 * - Same-core duplicate registrations are not reference-counted.
 */
IDF_CPP_EXPORT class [[nodiscard]] TickHookGuard {
public:
    TickHookGuard() noexcept = default;
    TickHookGuard(const TickHookGuard &) = delete("TickHookGuard is move-only");
    TickHookGuard &operator=(const TickHookGuard &) = delete("TickHookGuard is move-only");

    TickHookGuard(TickHookGuard &&other) noexcept;
    TickHookGuard &operator=(TickHookGuard &&other) noexcept;
    ~TickHookGuard() noexcept;

    [[nodiscard]] static Result<TickHookGuard> create(TickCallbackFn cb) noexcept;
    [[nodiscard]] static Result<TickHookGuard> create_for_cpu(TickCallbackFn cb,
                                                              CoreId core) noexcept;
    static Result<TickHookGuard> create(std::nullptr_t) =
        delete("TickHookGuard requires a non-null callback");
    static Result<TickHookGuard> create_for_cpu(std::nullptr_t, CoreId) =
        delete("TickHookGuard requires a non-null callback");

    void unregister() noexcept;
    [[nodiscard]] TickCallbackFn release() noexcept;
    [[nodiscard]] CoreId core() const noexcept;
    [[nodiscard]] bool is_registered() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    TickHookGuard(TickCallbackFn cb, CoreId core) noexcept;

    TickCallbackFn cb_{nullptr};
    CoreId core_{CoreId::Any};
};

} // namespace idf_cpp::rtos
