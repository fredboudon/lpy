// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/module.h"
#include "../core/parameterrecord.h"
#include "../model/graphic_kind.h"
#include <boost/iterator/iterator_facade.hpp>
#include <algorithm>
#include <any>
#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <variant>

namespace lpy::cpp {

namespace detail {
#define LPY_MODEL_OBJECT(...) __VA_ARGS__
#include "../model/detail/object_value.h"
#undef LPY_MODEL_OBJECT
#define LPY_MODEL_ABI(...) __VA_ARGS__
#include "../model/detail/model_abi.inc"
#undef LPY_MODEL_ABI
#define LPY_DYNAMIC_SCALAR(...) __VA_ARGS__
#include "../model/detail/dynamic_scalar.inc"
#undef LPY_DYNAMIC_SCALAR

    using ScalarValue = std::variant<bool, std::int64_t, std::uint64_t, double, std::string, ObjectValue>;

    inline ObjectValue makeTurtleVector(TurtleVector value) {
        static const CoordinateAccess coordinates{
            3,
            [](const void* input, double* output) {
                const auto& vector = *static_cast<const TurtleVector*>(input);
                std::copy(vector.begin(), vector.end(), output);
            },
            [](void* output, const double* input) {
                auto& vector = *static_cast<TurtleVector*>(output);
                std::copy_n(input, vector.size(), vector.begin());
            },
            [](const void* input) -> void* { return new TurtleVector(*static_cast<const TurtleVector*>(input)); },
            [](void* value) noexcept { delete static_cast<TurtleVector*>(value); }
        };
        auto owner = std::make_shared<TurtleVector>(value);
        return ObjectValue::make(owner.get(), nullptr, owner, false, &coordinates);
    }

    inline ScalarView viewScalar(const ScalarValue& value) noexcept {
        return std::visit([](const auto& scalar) { return scalarViewOf(scalar); }, value);
    }

    inline ScalarValue readScalar(ScalarView view) {
        switch (view.kind) {
        case ScalarKind::Boolean: return view.boolean;
        case ScalarKind::Signed: return view.signedInteger;
        case ScalarKind::Unsigned: return view.unsignedInteger;
        case ScalarKind::Real: return view.real;
        case ScalarKind::Text: return std::string(view.text, view.textSize);
        case ScalarKind::Object:
            if (view.object) return ObjectValue::share(*view.object);
            break;
        }
        throw std::invalid_argument("Invalid LPy scalar kind");
    }
}

// Owning interchange value used by pattern matching and the public accessors.
using ParameterValue = detail::ScalarValue;

class NativeArguments {
public:
    using value_type = ParameterValue;
    using Record = core::ParameterRecord<detail::RecordOps>;

    class Iterator : public boost::iterator_facade<Iterator, const ParameterValue,
                             boost::random_access_traversal_tag, ParameterValue> {
    public:
        Iterator() = default;
        Iterator(const NativeArguments* args, std::ptrdiff_t index) : args_(args), index_(index) {}
    private:
        friend class boost::iterator_core_access;
        void increment() { ++index_; }
        void decrement() { --index_; }
        void advance(std::ptrdiff_t n) { index_ += n; }
        std::ptrdiff_t distance_to(const Iterator& other) const { return other.index_ - index_; }
        bool equal(const Iterator& other) const { return args_ == other.args_ && index_ == other.index_; }
        ParameterValue dereference() const { return args_->at(index_); }
        const NativeArguments* args_ = nullptr;
        std::ptrdiff_t index_ = 0;
    };

    void setInline(const detail::RecordOps* ops, const void* source, std::shared_ptr<const void> library) {
        inline_.init(ops, source, std::move(library));
    }
    bool typed() const { return inline_.ops || record_; }
    std::size_t typedFieldCount() const {
        if (inline_.ops) return inline_.ops->count;
        return record_ ? record_.descriptor().count : 0;
    }
    std::size_t size() const { return typedFieldCount() + dynamic_.size(); }
    core::ParameterNamesView names() const {
        auto ops = inline_.ops ? inline_.ops : record_ ? &record_.descriptor() : detachedLayout_;
        if (!ops) return {};
        return {ops->names, ops->count, typed() ? 0 : core::ModuleClass::NOPOS};
    }
    Iterator begin() const { return {this, 0}; }
    Iterator end() const { return {this, static_cast<std::ptrdiff_t>(size())}; }
    ParameterValue front() const { return at(0); }
    ParameterValue operator[](std::size_t index) const { return at(index); }
    // The returned pointers borrow the module until its next modification.
    detail::FieldView field(std::size_t index) const {
        const auto typedCount = typedFieldCount();
        if (index < typedCount) {
            if (inline_.ops) return inline_.ops->field(inline_.bytes, index);
            return record_.descriptor().field(record_.data(), index);
        }
        detail::FieldView field{dynamic_.at(index - typedCount).view()};
        if (field.scalar.kind == detail::ScalarKind::Object && field.scalar.object) {
            field.address = field.scalar.object->value;
            field.coordinates = field.scalar.object->coordinates;
        }
        return field;
    }
    void setCoordinates(std::size_t index, const double* coords) {
        const auto initial = field(index);
        if (!initial.coordinates || !initial.coordinates->write)
            throw std::invalid_argument("C++ module field has no writable coordinates");
        const auto typedCount = typedFieldCount();
        if (index >= typedCount) {
            auto& field = dynamic_.at(index - typedCount);
            auto owner = field.get<detail::ObjectValue>();
            const auto* original = owner.view();
            std::shared_ptr<void> copy(initial.coordinates->copy(initial.address), initial.coordinates->destroy);
            initial.coordinates->write(copy.get(), coords);
            auto* address = copy.get();
            field = detail::DynamicScalar(detail::ObjectValue::make(address, original->type,
                std::make_pair(std::move(owner), std::move(copy)), true, initial.coordinates));
            return;
        }
        const auto writable = record_.descriptor().field(record_.writable(), index);
        writable.coordinates->write(const_cast<void*>(writable.address), coords);
    }
    ParameterValue at(std::size_t index) const {
        const auto value = field(index);
        if (value.type)
            return detail::ObjectValue::make(value.address, value.type, record_.owner(), true, value.coordinates);
        return detail::readScalar(value.scalar);
    }
    void set(std::size_t index, const ParameterValue& value) {
        const auto typedCount = typedFieldCount();
        if (index >= typedCount) {
            dynamic_.at(index - typedCount) = own(value);
        } else if (inline_.ops) {
            inline_.ops->write(inline_.bytes, index, detail::viewScalar(value));
        } else {
            record_.descriptor().write(record_.writable(), index, detail::viewScalar(value));
        }
    }
    // A query can append a field after the generated record without detaching it.
    void appendUntyped(const ParameterValue& value) { dynamic_.push_back(own(value)); }
    void push_back(const ParameterValue& value) { materialize(); appendUntyped(value); }
    void insert(Iterator it, const ParameterValue& value) {
        const auto index = it - begin();
        materialize();
        dynamic_.insert(dynamic_.begin() + index, own(value));
    }
    void erase(Iterator first, Iterator last) {
        const auto offset = first - begin(), stop = last - begin();
        materialize();
        dynamic_.erase(dynamic_.begin() + offset, dynamic_.begin() + stop);
    }
    bool operator==(const NativeArguments& other) const {
        return size() == other.size() && std::equal(begin(), end(), other.begin());
    }
    explicit NativeArguments(Record record) : record_(std::move(record)) {}
    NativeArguments() = default;

private:
    static detail::DynamicScalar own(const ParameterValue& value) {
        return std::visit([](const auto& field) { return detail::DynamicScalar(field); }, value);
    }
    void materialize() {
        if (typed()) {
            std::vector<detail::DynamicScalar> values;
            values.reserve(size());
            for (std::size_t i = 0; i < size(); ++i) values.push_back(own(at(i)));
            dynamic_.swap(values);
            detachedLayout_ = inline_.ops ? inline_.ops : &record_.descriptor();
            if (record_) inline_.library = record_.library();
            record_ = {};
            inline_.ops = nullptr;
        }
    }
    // Only trivial, scalar-only generated records use this storage. Placement
    // copy starts the actual Params object's lifetime, also on COW copies.
    struct InlineScalars {
        const detail::RecordOps* ops = nullptr;
        alignas(std::max_align_t) unsigned char bytes[detail::inlineRecordBytes]{};
        std::shared_ptr<const void> library;
        InlineScalars() = default;
        InlineScalars(const InlineScalars& other) { init(other.ops, other.bytes, other.library); }
        InlineScalars& operator=(const InlineScalars& other) {
            if (this != &other) init(other.ops, other.bytes, other.library);
            return *this;
        }
        void init(const detail::RecordOps* layout, const void* source, std::shared_ptr<const void> pin) {
            library = std::move(pin);
            ops = layout;
            if (ops) ops->copyInline(bytes, source);
        }
    };
    const detail::RecordOps* detachedLayout_ = nullptr;
    InlineScalars inline_;
    Record record_;
    std::vector<detail::DynamicScalar> dynamic_;
};

LPY_CPP_API std::string formatField(const core::ParamModule&, std::size_t, const core::render::TextFormat&, bool);
extern LPY_CPP_API const core::render::TurtleAdapter nativeTurtleAdapter;

inline bool hasNativeOrAbsentArguments(const core::ParamModule& module)
{
    return !module.hasArgumentStorage() || module.hasArgumentLayout<NativeArguments>();
}
} // namespace lpy::cpp

namespace lpy::core {
template<> struct ArgumentPresentation<cpp::NativeArguments> {
    static LPY_CPP_API const render::TurtleAdapter* const turtle;
    static constexpr auto format = &cpp::formatField;
};
template<> struct ArgumentNames<cpp::NativeArguments> {
    static constexpr auto get = +[](const cpp::NativeArguments& args) { return args.names(); };
};
} // namespace lpy::core
