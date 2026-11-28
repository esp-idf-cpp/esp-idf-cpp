#pragma once

/**
 * @file command.hpp
 * @brief Compile-time mutually-exclusive `Command` descriptors and RAII `ScopedCommand` guards.
 *
 * Verification Status: Contract-Verified [Mode B+]
 */

#include <cstddef>
#include <memory>
#include <optional>
#include <type_traits>

#include "idf_cpp/core/export.hpp"
#include "idf_cpp/core/result.hpp"
#include "idf_cpp/core/string_and_bytes.hpp"

namespace idf_cpp::console {

IDF_CPP_EXPORT using CommandFn = int (*)(int argc, char **argv) noexcept;
IDF_CPP_EXPORT using ContextCommandFn = int (*)(void *context, int argc, char **argv) noexcept;

/**
 * @brief Console command descriptor enforcing mutual exclusion between stateless and context callbacks.
 *
 * @warning CRITICAL LIFETIME CONTRACT: `name`, `help`, `context`, AND `argtable` MUST all remain
 *          valid until the command is deregistered or the `ConsoleSession` / `Repl` is torn down
 *          (`commands.c` dereferences `argtable` dynamically during `help`!). `name` must be
 *          non-empty and contain no spaces.
 */
IDF_CPP_EXPORT class Command {
public:
    Command() = delete("construct via Command::stateless(), with_context(), or typed()");

    [[nodiscard]] static constexpr Command
    stateless(zstring_view name, CommandFn fn, zstring_view help = {},
              std::optional<zstring_view> hint = std::nullopt, void *argtable = nullptr) noexcept {
        return Command{name, help, hint, fn, nullptr, nullptr, argtable};
    }

    static Command stateless(zstring_view, std::nullptr_t, zstring_view = {},
                             std::optional<zstring_view> = std::nullopt, void * = nullptr) =
        delete("Command::stateless requires a non-null handler");

    [[nodiscard]] static constexpr Command
    with_context(zstring_view name, ContextCommandFn fn, void *context, zstring_view help = {},
                 std::optional<zstring_view> hint = std::nullopt,
                 void *argtable = nullptr) noexcept {
        return Command{name, help, hint, nullptr, fn, context, argtable};
    }

    static Command with_context(zstring_view, std::nullptr_t, void *, zstring_view = {},
                                std::optional<zstring_view> = std::nullopt, void * = nullptr) =
        delete("Command::with_context requires a non-null handler");

    template <typename Ctx, int (*Fn)(Ctx &, int, char **) noexcept>
    [[nodiscard]] static constexpr Command
    typed(zstring_view name, Ctx &ctx, zstring_view help = {},
          std::optional<zstring_view> hint = std::nullopt, void *argtable = nullptr) noexcept {
        return with_context(
            name,
            [](void *raw_ctx, int argc, char **argv) noexcept -> int {
                return Fn(*static_cast<Ctx *>(raw_ctx), argc, argv);
            },
            const_cast<void *>(static_cast<const void *>(std::addressof(ctx))), help, hint,
            argtable);
    }

    template <typename Ctx, int (*Fn)(Ctx &, int, char **) noexcept>
    static Command typed(zstring_view, const Ctx &&, zstring_view = {},
                         std::optional<zstring_view> = std::nullopt, void * = nullptr) =
        delete("Command::typed requires an lvalue context outliving command registration");

    [[nodiscard]] constexpr zstring_view name() const noexcept { return name_; }
    [[nodiscard]] constexpr zstring_view help() const noexcept { return help_; }
    [[nodiscard]] constexpr std::optional<zstring_view> hint() const noexcept { return hint_; }
    [[nodiscard]] constexpr CommandFn stateless_fn() const noexcept { return func_; }
    [[nodiscard]] constexpr ContextCommandFn context_fn() const noexcept { return func_w_context_; }
    [[nodiscard]] constexpr void *context() const noexcept { return context_; }
    [[nodiscard]] constexpr void *argtable() const noexcept { return argtable_; }
    [[nodiscard]] constexpr bool has_context() const noexcept { return func_w_context_ != nullptr; }

private:
    constexpr Command(zstring_view name, zstring_view help, std::optional<zstring_view> hint,
                      CommandFn func, ContextCommandFn func_w_context, void *context,
                      void *argtable) noexcept
        : name_(name),
          help_(help),
          hint_(hint),
          func_(func),
          func_w_context_(func_w_context),
          context_(context),
          argtable_(argtable) {}

    zstring_view name_;
    zstring_view help_;
    std::optional<zstring_view> hint_;
    CommandFn func_;
    ContextCommandFn func_w_context_;
    void *context_;
    void *argtable_;
};

/**
 * @brief Move-only RAII guard that deregisters a console command upon scope exit.
 *
 * Must be destroyed before the owning `ConsoleSession` or `Repl` is torn down.
 */
IDF_CPP_EXPORT class [[nodiscard]] ScopedCommand {
public:
    ScopedCommand() noexcept = default;
    ScopedCommand(const ScopedCommand &) = delete("ScopedCommand owns a unique command registration");
    ScopedCommand &operator=(const ScopedCommand &) =
        delete("ScopedCommand owns a unique command registration");

    ScopedCommand(ScopedCommand &&other) noexcept;
    ScopedCommand &operator=(ScopedCommand &&other) noexcept;
    ~ScopedCommand() noexcept;

    [[nodiscard]] Status deregister() noexcept;
    [[nodiscard]] zstring_view release() noexcept;
    [[nodiscard]] zstring_view name() const noexcept;
    [[nodiscard]] bool is_registered() const noexcept;
    [[nodiscard]] explicit operator bool() const noexcept;

private:
    friend class ConsoleSession;
    explicit ScopedCommand(zstring_view name) noexcept;

    zstring_view name_{};
    bool registered_{false};
};

} // namespace idf_cpp::console
