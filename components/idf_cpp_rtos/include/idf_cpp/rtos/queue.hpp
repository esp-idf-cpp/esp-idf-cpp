#pragma once

/**
 * @file queue.hpp
 * @brief Strongly typed FreeRTOS `Queue<T>`, `QueueView<T>`, `QueueSet`, and `queue_registry`.
 *
 * Verification Status: Contract-Verified [Mode B+]
 *
 * Contracts:
 * - `QueuePayload<T>` rejects cv-qualified, array, polymorphic, and non-trivially-copyable types (`AUD-004`).
 * - Owning `Queue<T>` validates `capacity_ == 1` race-free on `overwrite*()`. Non-owning
 *   `QueueView<T>::overwrite*()` carries a caller precondition of `uxQueueLength == 1` (`AUD-004`).
 * - Template `*_from_isr()` methods are `IDF_CPP_FORCE_INLINE` (zero `IDF_CPP_IRAM_ATTR` on templates per
 *   `CHARTER-004` COMDAT rule). Non-template `QueueSet::select_from_isr()` is `IDF_CPP_IRAM_ATTR` in `.cpp`.
 */

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "freertos/queue.h"
#include "idf_cpp/core/callback_and_isr.hpp"
#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/string_and_bytes.hpp"
#include "idf_cpp/rtos/time.hpp"

namespace idf_cpp::rtos {

IDF_CPP_EXPORT template <typename T>
concept QueuePayload = std::is_object_v<T> && !std::is_array_v<T> && !std::is_const_v<T> &&
                       !std::is_volatile_v<T> && std::is_trivially_copyable_v<T> &&
                       !std::is_polymorphic_v<T> && (sizeof(T) > 0U);

IDF_CPP_EXPORT struct StaticQueueBuffers {
    uint8_t *storage{nullptr};
    StaticQueue_t *control_block{nullptr};
};

/// Pinned (non-copyable, non-movable) static storage for `Queue<T>::create_static()`.
IDF_CPP_EXPORT template <QueuePayload T, UBaseType_t Capacity>
    requires(Capacity >= 1U)
class StaticQueueStorage {
public:
    static constexpr UBaseType_t kCapacity = Capacity;
    static constexpr std::size_t kStorageBytes = static_cast<std::size_t>(Capacity) * sizeof(T);

    constexpr StaticQueueStorage() noexcept = default;
    StaticQueueStorage(const StaticQueueStorage &) =
        delete("StaticQueueStorage is pinned in memory while referenced by FreeRTOS");
    StaticQueueStorage &operator=(const StaticQueueStorage &) =
        delete("StaticQueueStorage is pinned in memory while referenced by FreeRTOS");
    StaticQueueStorage(StaticQueueStorage &&) =
        delete("StaticQueueStorage cannot be moved after initialization");
    StaticQueueStorage &operator=(StaticQueueStorage &&) =
        delete("StaticQueueStorage cannot be moved after initialization");
    ~StaticQueueStorage() noexcept = default;

private:
    template <QueuePayload U>
    friend class Queue;

    StaticQueue_t control_block_{};
    alignas(T) std::array<uint8_t, kStorageBytes> storage_{};
};

/**
 * @brief Non-owning, trivially copyable view of a FreeRTOS queue (`sizeof == sizeof(QueueHandle_t)`).
 *
 * Serves as the typed C++/driver seam (`C06` UART/events). Does NOT verify item size or queue
 * capacity dynamically; callers constructing via `from_raw()` must match `sizeof(T)`.
 */
IDF_CPP_EXPORT template <QueuePayload T>
class QueueView {
public:
    constexpr QueueView() noexcept = default;

    [[nodiscard]] static constexpr Result<QueueView<T>> from_raw(QueueHandle_t handle) noexcept {
        if (handle == nullptr) {
            return std::unexpected(Error::invalid_arg());
        }
        return QueueView<T>{handle};
    }

    [[nodiscard]] constexpr QueueHandle_t native_handle() const noexcept { return handle_; }
    [[nodiscard]] constexpr QueueSetMemberHandle_t raw_queue_set_member() const noexcept {
        return handle_;
    }
    [[nodiscard]] constexpr bool is_valid() const noexcept { return handle_ != nullptr; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return is_valid(); }

    [[nodiscard]] Status send(const T &item, Timeout timeout = kWaitForever) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        if (xQueueSend(handle_, std::addressof(item), timeout.raw_ticks()) != pdPASS) {
            return std::unexpected(Error::timeout());
        }
        return {};
    }

    [[nodiscard]] bool try_send(const T &item) const noexcept {
        return send(item, kNoWaitTag).has_value();
    }

    [[nodiscard]] Status send_front(const T &item, Timeout timeout = kWaitForever) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        if (xQueueSendToFront(handle_, std::addressof(item), timeout.raw_ticks()) != pdPASS) {
            return std::unexpected(Error::timeout());
        }
        return {};
    }

    [[nodiscard]] bool try_send_front(const T &item) const noexcept {
        return send_front(item, kNoWaitTag).has_value();
    }

    /// @pre Underlying FreeRTOS queue MUST have been created with capacity == 1 (triggers
    ///      `configASSERT(uxLength == 1)` otherwise; use `Queue<T>::overwrite()` for checked access).
    [[nodiscard]] Status overwrite(const T &item) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        (void)xQueueOverwrite(handle_, std::addressof(item));
        return {};
    }

    [[nodiscard]] Result<T> receive(Timeout timeout = kWaitForever) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        std::array<uint8_t, sizeof(T)> raw{};
        if (xQueueReceive(handle_, raw.data(), timeout.raw_ticks()) != pdPASS) {
            return std::unexpected(Error::timeout());
        }
        return std::bit_cast<T>(raw);
    }

    [[nodiscard]] Result<T> try_receive() const noexcept { return receive(kNoWaitTag); }

    [[nodiscard]] Status receive_into(T &out, Timeout timeout = kWaitForever) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        if (xQueueReceive(handle_, std::addressof(out), timeout.raw_ticks()) != pdPASS) {
            return std::unexpected(Error::timeout());
        }
        return {};
    }

    [[nodiscard]] Result<T> peek(Timeout timeout = kWaitForever) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        std::array<uint8_t, sizeof(T)> raw{};
        if (xQueuePeek(handle_, raw.data(), timeout.raw_ticks()) != pdPASS) {
            return std::unexpected(Error::timeout());
        }
        return std::bit_cast<T>(raw);
    }

    [[nodiscard]] Result<T> try_peek() const noexcept { return peek(kNoWaitTag); }

    [[nodiscard]] Status reset() const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        return (xQueueReset(handle_) == pdPASS) ? Status{} : std::unexpected(Error::fail());
    }

    [[nodiscard]] UBaseType_t messages_waiting() const noexcept {
        return is_valid() ? uxQueueMessagesWaiting(handle_) : 0U;
    }

    [[nodiscard]] UBaseType_t spaces_available() const noexcept {
        return is_valid() ? uxQueueSpacesAvailable(handle_) : 0U;
    }

    [[nodiscard]] bool empty() const noexcept { return messages_waiting() == 0U; }

    [[nodiscard]] bool full() const noexcept { return is_valid() && spaces_available() == 0U; }

    [[nodiscard]] std::optional<StaticQueueBuffers> static_buffers() const noexcept {
        if (!is_valid()) {
            return std::nullopt;
        }
        StaticQueueBuffers out{};
        if (xQueueGetStaticBuffers(handle_, &out.storage, &out.control_block) != pdTRUE) {
            return std::nullopt;
        }
        return out;
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Status send_from_isr(core::IsrContext ctx,
                                                        const T &item) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        if (xQueueSendFromISR(handle_, std::addressof(item), ctx.yield_token().raw_woken_ptr()) !=
            pdPASS) {
            return std::unexpected(Error::timeout());
        }
        return {};
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Status send_front_from_isr(core::IsrContext ctx,
                                                              const T &item) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        if (xQueueSendToFrontFromISR(handle_, std::addressof(item),
                                     ctx.yield_token().raw_woken_ptr()) != pdPASS) {
            return std::unexpected(Error::timeout());
        }
        return {};
    }

    /// @pre Underlying FreeRTOS queue MUST have been created with capacity == 1.
    [[nodiscard]] IDF_CPP_FORCE_INLINE Status overwrite_from_isr(core::IsrContext ctx,
                                                             const T &item) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        (void)xQueueOverwriteFromISR(handle_, std::addressof(item),
                                     ctx.yield_token().raw_woken_ptr());
        return {};
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Result<T> receive_from_isr(core::IsrContext ctx) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        std::array<uint8_t, sizeof(T)> raw{};
        if (xQueueReceiveFromISR(handle_, raw.data(), ctx.yield_token().raw_woken_ptr()) !=
            pdPASS) {
            return std::unexpected(Error::timeout());
        }
        return std::bit_cast<T>(raw);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Status receive_into_from_isr(core::IsrContext ctx,
                                                                T &out) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        if (xQueueReceiveFromISR(handle_, std::addressof(out),
                                 ctx.yield_token().raw_woken_ptr()) != pdPASS) {
            return std::unexpected(Error::timeout());
        }
        return {};
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Result<T> peek_from_isr(core::IsrContext) const noexcept {
        if (!is_valid()) {
            return std::unexpected(Error::invalid_state());
        }
        std::array<uint8_t, sizeof(T)> raw{};
        if (xQueuePeekFromISR(handle_, raw.data()) != pdPASS) {
            return std::unexpected(Error::timeout());
        }
        return std::bit_cast<T>(raw);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE UBaseType_t
    messages_waiting_from_isr(core::IsrContext) const noexcept {
        return is_valid() ? uxQueueMessagesWaitingFromISR(handle_) : 0U;
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE bool is_empty_from_isr(core::IsrContext) const noexcept {
        return !is_valid() || (xQueueIsQueueEmptyFromISR(handle_) != pdFALSE);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE bool is_full_from_isr(core::IsrContext) const noexcept {
        return is_valid() && (xQueueIsQueueFullFromISR(handle_) != pdFALSE);
    }

    [[nodiscard]] friend constexpr bool operator==(QueueView, QueueView) noexcept = default;

private:
    explicit constexpr QueueView(QueueHandle_t handle) noexcept : handle_(handle) {}

    QueueHandle_t handle_{nullptr};
};

static_assert(std::is_trivially_copyable_v<QueueView<uint32_t>>,
              "QueueView must remain trivially copyable");
static_assert(sizeof(QueueView<uint32_t>) == sizeof(QueueHandle_t),
              "QueueView must match QueueHandle_t size");

/**
 * @brief Move-only RAII owner for typed FreeRTOS queues (`Dynamic`, `WithCaps`, and `Static`).
 *
 * Stores `capacity_` at creation so `overwrite()` and `overwrite_from_isr()` verify
 * `capacity_ == 1` race-free (returning `Error::invalid_state()` otherwise, `AUD-004`).
 */
IDF_CPP_EXPORT template <QueuePayload T>
class [[nodiscard]] Queue {
public:
    constexpr Queue() noexcept = default;
    Queue(const Queue &) = delete("Queue is move-only; pass QueueView<T> via view()");
    Queue &operator=(const Queue &) = delete("Queue is move-only; pass QueueView<T> via view()");

    Queue(Queue &&other) noexcept
        : handle_(std::exchange(other.handle_, nullptr)),
          capacity_(std::exchange(other.capacity_, 0U)),
          delete_with_caps_(std::exchange(other.delete_with_caps_, false)) {}

    Queue &operator=(Queue &&other) noexcept {
        if (this != &other) {
            destroy_handle();
            handle_ = std::exchange(other.handle_, nullptr);
            capacity_ = std::exchange(other.capacity_, 0U);
            delete_with_caps_ = std::exchange(other.delete_with_caps_, false);
        }
        return *this;
    }

    ~Queue() noexcept { destroy_handle(); }

    [[nodiscard]] static Result<Queue> create(UBaseType_t capacity) noexcept {
        if (capacity == 0U) {
            return std::unexpected(Error::invalid_arg());
        }
        QueueHandle_t raw = xQueueCreate(capacity, static_cast<UBaseType_t>(sizeof(T)));
        if (raw == nullptr) {
            return std::unexpected(Error::no_mem());
        }
        return Queue{raw, capacity, false};
    }

    [[nodiscard]] static Result<Queue> create_with_caps(UBaseType_t capacity,
                                                        UBaseType_t memory_caps) noexcept {
        if (capacity == 0U) {
            return std::unexpected(Error::invalid_arg());
        }
        QueueHandle_t raw =
            xQueueCreateWithCaps(capacity, static_cast<UBaseType_t>(sizeof(T)), memory_caps);
        if (raw == nullptr) {
            return std::unexpected(Error::no_mem());
        }
        return Queue{raw, capacity, true};
    }

    template <UBaseType_t Capacity>
    [[nodiscard]] static Result<Queue>
    create_static(StaticQueueStorage<T, Capacity> &storage) noexcept {
        QueueHandle_t raw = xQueueCreateStatic(Capacity, static_cast<UBaseType_t>(sizeof(T)),
                                               storage.storage_.data(), &storage.control_block_);
        if (raw == nullptr) {
            return std::unexpected(Error::invalid_arg());
        }
        return Queue{raw, Capacity, false};
    }

    template <UBaseType_t Capacity>
    static Result<Queue> create_static(StaticQueueStorage<T, Capacity> &&) =
        delete("StaticQueueStorage must outlive the Queue; pass a persistent lvalue");

    [[nodiscard]] constexpr UBaseType_t capacity() const noexcept { return capacity_; }
    [[nodiscard]] constexpr QueueView<T> view() const noexcept {
        return is_valid() ? *QueueView<T>::from_raw(handle_) : QueueView<T>{};
    }
    [[nodiscard]] constexpr QueueHandle_t native_handle() const noexcept { return handle_; }
    [[nodiscard]] constexpr QueueSetMemberHandle_t raw_queue_set_member() const noexcept {
        return handle_;
    }
    [[nodiscard]] constexpr bool is_valid() const noexcept { return handle_ != nullptr; }
    [[nodiscard]] constexpr explicit operator bool() const noexcept { return is_valid(); }

    [[nodiscard]] Status send(const T &item, Timeout timeout = kWaitForever) noexcept {
        return view().send(item, timeout);
    }

    [[nodiscard]] bool try_send(const T &item) noexcept { return view().try_send(item); }

    [[nodiscard]] Status send_front(const T &item, Timeout timeout = kWaitForever) noexcept {
        return view().send_front(item, timeout);
    }

    [[nodiscard]] bool try_send_front(const T &item) noexcept {
        return view().try_send_front(item);
    }

    [[nodiscard]] Status overwrite(const T &item) noexcept {
        if (!is_valid() || capacity_ != 1U) {
            return std::unexpected(Error::invalid_state());
        }
        return view().overwrite(item);
    }

    [[nodiscard]] Result<T> receive(Timeout timeout = kWaitForever) noexcept {
        return view().receive(timeout);
    }

    [[nodiscard]] Result<T> try_receive() noexcept { return view().try_receive(); }

    [[nodiscard]] Status receive_into(T &out, Timeout timeout = kWaitForever) noexcept {
        return view().receive_into(out, timeout);
    }

    [[nodiscard]] Result<T> peek(Timeout timeout = kWaitForever) const noexcept {
        return view().peek(timeout);
    }

    [[nodiscard]] Result<T> try_peek() const noexcept { return view().try_peek(); }

    [[nodiscard]] Status reset() noexcept { return view().reset(); }

    [[nodiscard]] UBaseType_t messages_waiting() const noexcept {
        return view().messages_waiting();
    }

    [[nodiscard]] UBaseType_t spaces_available() const noexcept {
        return view().spaces_available();
    }

    [[nodiscard]] bool empty() const noexcept { return view().empty(); }
    [[nodiscard]] bool full() const noexcept { return view().full(); }

    [[nodiscard]] std::optional<StaticQueueBuffers> static_buffers() const noexcept {
        return view().static_buffers();
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Status send_from_isr(core::IsrContext ctx,
                                                        const T &item) noexcept {
        return view().send_from_isr(ctx, item);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Status send_front_from_isr(core::IsrContext ctx,
                                                              const T &item) noexcept {
        return view().send_front_from_isr(ctx, item);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Status overwrite_from_isr(core::IsrContext ctx,
                                                             const T &item) noexcept {
        if (!is_valid() || capacity_ != 1U) {
            return std::unexpected(Error::invalid_state());
        }
        return view().overwrite_from_isr(ctx, item);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Result<T> receive_from_isr(core::IsrContext ctx) noexcept {
        return view().receive_from_isr(ctx);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Status receive_into_from_isr(core::IsrContext ctx,
                                                                T &out) noexcept {
        return view().receive_into_from_isr(ctx, out);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE Result<T> peek_from_isr(core::IsrContext ctx) const noexcept {
        return view().peek_from_isr(ctx);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE UBaseType_t
    messages_waiting_from_isr(core::IsrContext ctx) const noexcept {
        return view().messages_waiting_from_isr(ctx);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE bool is_empty_from_isr(core::IsrContext ctx) const noexcept {
        return view().is_empty_from_isr(ctx);
    }

    [[nodiscard]] IDF_CPP_FORCE_INLINE bool is_full_from_isr(core::IsrContext ctx) const noexcept {
        return view().is_full_from_isr(ctx);
    }

private:
    Queue(QueueHandle_t handle, UBaseType_t capacity, bool delete_with_caps) noexcept
        : handle_(handle), capacity_(capacity), delete_with_caps_(delete_with_caps) {}

    void destroy_handle() noexcept {
        const QueueHandle_t old = std::exchange(handle_, nullptr);
        capacity_ = 0U;
        const bool with_caps = std::exchange(delete_with_caps_, false);
        if (old != nullptr) {
            if (with_caps) {
                vQueueDeleteWithCaps(old);
            } else {
                vQueueDelete(old);
            }
        }
    }

    QueueHandle_t handle_{nullptr};
    UBaseType_t capacity_{0U};
    bool delete_with_caps_{false};
};

/// Satisfied by `Queue<T>`, `QueueView<T>`, `BinarySemaphore`, and `CountingSemaphore`
/// (deliberately excludes `Mutex` and `RecursiveMutex` to preserve priority inheritance).
IDF_CPP_EXPORT template <typename T>
concept QueueSetMember = requires(const T &member) {
    { member.raw_queue_set_member() } noexcept -> std::same_as<QueueSetMemberHandle_t>;
};

/// Handle token returned by `QueueSet::select*()` identifying which member has data/tokens ready.
IDF_CPP_EXPORT class QueueSetReadyMember {
public:
    constexpr QueueSetReadyMember() noexcept = default;
    explicit constexpr QueueSetReadyMember(QueueSetMemberHandle_t handle) noexcept
        : handle_(handle) {}

    [[nodiscard]] constexpr QueueSetMemberHandle_t native_handle() const noexcept {
        return handle_;
    }

    template <QueueSetMember M>
    [[nodiscard]] constexpr bool matches(const M &member) const noexcept {
        return handle_ != nullptr && handle_ == member.raw_queue_set_member();
    }

    [[nodiscard]] friend constexpr bool operator==(QueueSetReadyMember,
                                                   QueueSetReadyMember) noexcept = default;

private:
    QueueSetMemberHandle_t handle_{nullptr};
};

/**
 * @brief Dynamic-only FreeRTOS queue set (`xQueueCreateSet`).
 *
 * Contracts:
 * - Members MUST be empty when `add()` or `remove()` is called; `event_capacity` should equal
 *   the sum of member capacities (1 for binary semaphores).
 * - Never read/take directly from a member without first receiving its token from `select*()`.
 * - `RingBuffer` (`C02B`) attaches via `native_handle()` (`AUD-009`).
 */
IDF_CPP_EXPORT class [[nodiscard]] QueueSet {
public:
    QueueSet() noexcept = default;
    QueueSet(const QueueSet &) = delete("QueueSet is move-only");
    QueueSet &operator=(const QueueSet &) = delete("QueueSet is move-only");

    QueueSet(QueueSet &&other) noexcept;
    QueueSet &operator=(QueueSet &&other) noexcept;
    ~QueueSet() noexcept;

    [[nodiscard]] static Result<QueueSet> create(UBaseType_t event_capacity) noexcept;

    template <QueueSetMember M>
    [[nodiscard]] Status add(const M &member) noexcept {
        return add_raw(member.raw_queue_set_member());
    }

    template <QueueSetMember M>
    [[nodiscard]] Status remove(const M &member) noexcept {
        return remove_raw(member.raw_queue_set_member());
    }

    [[nodiscard]] std::optional<QueueSetReadyMember>
    select(Timeout timeout = kWaitForever) noexcept;
    [[nodiscard]] std::optional<QueueSetReadyMember> select_from_isr(core::IsrContext ctx) noexcept;

    [[nodiscard]] QueueSetHandle_t native_handle() const noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    explicit QueueSet(QueueSetHandle_t handle) noexcept;

    [[nodiscard]] Status add_raw(QueueSetMemberHandle_t member) noexcept;
    [[nodiscard]] Status remove_raw(QueueSetMemberHandle_t member) noexcept;

    QueueSetHandle_t handle_{nullptr};
};

#if defined(configQUEUE_REGISTRY_SIZE) && (configQUEUE_REGISTRY_SIZE > 0)
/// Kernel-aware debugger registry (`configQUEUE_REGISTRY_SIZE > 0`) for queues, semaphores, and mutexes.
namespace queue_registry {

/**
 * @brief Compile-time string-literal wrapper preventing dangling stack pointers in `vQueueAddToRegistry()`.
 */
IDF_CPP_EXPORT class StaticLabel {
public:
    template <std::size_t N>
        requires(N >= 1U)
    consteval StaticLabel(const char (&lit)[N]) noexcept : text_(lit) {
        if (lit[N - 1U] != '\0') {
            const char *invalid = nullptr;
            (void)*invalid;
        }
    }

    StaticLabel(std::nullptr_t) = delete("StaticLabel requires a compile-time string literal");
    template <std::size_t N>
    StaticLabel(char (&)[N]) = delete("StaticLabel requires a compile-time string literal");
    template <typename P>
        requires(std::same_as<std::remove_cvref_t<P>, const char *> ||
                 std::same_as<std::remove_cvref_t<P>, char *>)
    StaticLabel(P) = delete("StaticLabel requires a compile-time string literal");

    [[nodiscard]] constexpr const char *c_str() const noexcept { return text_; }
    [[nodiscard]] constexpr core::zstring_view view() const noexcept {
        return core::zstring_view::from_c_str(text_);
    }

private:
    const char *text_;
};

IDF_CPP_EXPORT template <typename HandleOwner>
concept RegistryTarget = requires(const HandleOwner &owner) {
    { owner.native_handle() } noexcept -> std::same_as<QueueHandle_t>;
};

IDF_CPP_EXPORT void add(QueueHandle_t handle, StaticLabel label) noexcept;

IDF_CPP_EXPORT template <RegistryTarget T>
void add(const T &target, StaticLabel label) noexcept {
    add(target.native_handle(), label);
}

IDF_CPP_EXPORT void remove(QueueHandle_t handle) noexcept;

IDF_CPP_EXPORT template <RegistryTarget T>
void remove(const T &target) noexcept {
    remove(target.native_handle());
}

IDF_CPP_EXPORT [[nodiscard]] std::optional<core::zstring_view> name(QueueHandle_t handle) noexcept;

IDF_CPP_EXPORT template <RegistryTarget T>
[[nodiscard]] std::optional<core::zstring_view> name(const T &target) noexcept {
    return name(target.native_handle());
}

} // namespace queue_registry
#endif

} // namespace idf_cpp::rtos
