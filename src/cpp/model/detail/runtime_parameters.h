// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "runtime.h"

namespace lpy::model::detail {
namespace {

struct RuntimeParameterSlotBase;

// The generated model has one translation unit. Internal linkage also keeps
// independent copies of a loaded model from sharing a registry or its values.
RuntimeParameterSlotBase* runtimeParameterHead = nullptr;
RuntimeParameterSlotBase** runtimeParameterTail = &runtimeParameterHead;

struct RuntimeParameterSlotBase {
    explicit RuntimeParameterSlotBase(const char* parameterName) : name(parameterName) {
        *runtimeParameterTail = this;
        runtimeParameterTail = &next;
    }

    virtual RuntimeParameterView read() const noexcept = 0;
    virtual void prepare(ScalarView value) = 0;
    virtual void commit() noexcept = 0;
    virtual void discard() noexcept = 0;

    const char* name;
    RuntimeParameterSlotBase* next = nullptr;
};

template<class T>
T runtimeParameterValue(ScalarView value)
{
    if constexpr (graphicKind<T> != GraphicKind::None) {
        return T(value);
    } else if constexpr (std::is_same_v<T, bool>) {
        if (value.kind == ScalarKind::Boolean) return value.boolean;
    } else if constexpr (std::is_integral_v<T>) {
        if (value.kind == ScalarKind::Signed) return lpy_directive_integer<T>(value.signedInteger);
        if (value.kind == ScalarKind::Unsigned) return lpy_directive_integer<T>(value.unsignedInteger);
    } else if constexpr (std::is_floating_point_v<T>) {
        if (value.kind == ScalarKind::Real && std::isfinite(value.real) &&
            std::abs(value.real) <= std::numeric_limits<T>::max()) return static_cast<T>(value.real);
    } else if constexpr (std::is_same_v<T, std::string>) {
        if (value.kind == ScalarKind::Text) return std::string(value.text, value.textSize);
    }
    throw std::invalid_argument("Runtime parameter value has an incompatible type or range");
}

template<class T, class Source>
T runtimeParameterDefault(Source&& source)
{
    using Value = std::decay_t<Source>;
    if constexpr (graphicKind<T> != GraphicKind::None && std::is_same_v<T, Value>) {
        if (!source) return T{};
    } else if constexpr (std::is_same_v<T, std::string> && std::is_same_v<Value, std::nullptr_t>) {
        throw std::invalid_argument("Null runtime parameter string default");
    } else if constexpr (std::is_same_v<T, std::string> && std::is_constructible_v<T, Source>) {
        if constexpr (std::is_pointer_v<Value>) {
            if (!source) throw std::invalid_argument("Null runtime parameter string default");
        }
        return T(std::forward<Source>(source));
    } else if constexpr (std::is_floating_point_v<T> && std::is_arithmetic_v<Value> &&
                         !std::is_same_v<Value, bool>) {
        const auto real = static_cast<long double>(source);
        if (std::isfinite(real) && std::abs(real) <= std::numeric_limits<T>::max())
            return static_cast<T>(real);
    } else if constexpr ((std::is_integral_v<Value> && sizeof(Value) <= sizeof(std::uint64_t)) ||
                         std::is_floating_point_v<Value>) {
        return runtimeParameterValue<T>(scalarViewOf(source));
    }
    throw std::invalid_argument("Runtime parameter default has an incompatible type or range");
}

template<class T>
class RuntimeParameterSlot final : public RuntimeParameterSlotBase {
    static_assert(std::is_same_v<T, std::remove_cv_t<T>> &&
                  ((std::is_integral_v<T> && sizeof(T) <= sizeof(std::uint64_t)) ||
                   std::is_same_v<T, float> || std::is_same_v<T, double> || std::is_same_v<T, std::string> ||
                   graphicKind<T> != GraphicKind::None),
                  "LPY_PARAMETER requires a supported scalar or graphical type");

public:
    template<class Initializer>
    RuntimeParameterSlot(const char* name, Initializer init) noexcept : RuntimeParameterSlotBase(name) {
        try {
            default_ = init();
            value_ = default_;
            validDefault_ = true;
        } catch (...) {
            // Report the error after loading, where it can be handled by the host.
        }
    }

    const T& get() const noexcept { return value_; }

    RuntimeParameterView read() const noexcept override {
        return {name, scalarViewOf(default_), scalarViewOf(value_), validDefault_, graphicKind<T>};
    }

    void prepare(ScalarView value) override { pending_.emplace(runtimeParameterValue<T>(value)); }
    void commit() noexcept override {
        value_ = std::move(*pending_);
        pending_.reset();
    }
    void discard() noexcept override { pending_.reset(); }

private:
    T default_{};
    T value_{};
    std::optional<T> pending_;
    bool validDefault_ = false;
};

[[maybe_unused]] const void* readRuntimeParameter(const void* previous, RuntimeParameterView* view) noexcept
{
    auto* slot = previous ? static_cast<const RuntimeParameterSlotBase*>(previous)->next : runtimeParameterHead;
    if (slot) *view = slot->read();
    return slot;
}

[[maybe_unused]] RuntimeParameterStatus writeRuntimeParameters(const RuntimeParameterUpdate* updates,
                                                               std::size_t count, std::size_t* failed) noexcept
{
    const auto slot = [](const RuntimeParameterUpdate& update) {
        return const_cast<RuntimeParameterSlotBase*>(static_cast<const RuntimeParameterSlotBase*>(update.slot));
    };
    std::size_t index = 0;
    RuntimeParameterStatus status;
    try {
        for (; index < count; ++index) slot(updates[index])->prepare(updates[index].value);
        for (std::size_t i = 0; i < count; ++i) slot(updates[i])->commit();
        return RuntimeParameterStatus::Success;
    } catch (const std::logic_error&) {
        status = RuntimeParameterStatus::InvalidValue;
    } catch (...) {
        status = RuntimeParameterStatus::Failed;
    }
    *failed = index;
    for (std::size_t i = 0; i < index; ++i) slot(updates[i])->discard();
    return status;
}

} // namespace
} // namespace lpy::model::detail
