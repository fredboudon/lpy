// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/module.h"
#include "../core/parameterrecord.h"
#include <boost/iterator/iterator_facade.hpp>
#include <atomic>
#include <cstdint>
#include <string>
#include <variant>

namespace lpy::cpp {
using core::Module;

namespace detail {
#define LPY_MODEL_OBJECT(...) __VA_ARGS__
#include "object_value.h"
#undef LPY_MODEL_OBJECT
#define LPY_MODEL_ABI(...) __VA_ARGS__
#include "model_abi.inc"
#undef LPY_MODEL_ABI
}

template<class Parameter>
using BasicParamModule = core::ParamModuleWithArguments<Parameter>;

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

    std::size_t size() const { return record_ ? record_.descriptor().count : dynamic_.size(); }
    Iterator begin() const { return {this, 0}; }
    Iterator end() const { return {this, static_cast<std::ptrdiff_t>(size())}; }
    ParameterValue front() const { return at(0); }
    ParameterValue operator[](std::size_t index) const { return at(index); }
    // The returned pointers borrow the module until its next modification.
    detail::FieldView field(std::size_t index) const {
        if (index >= size()) throw std::out_of_range("module argument index");
        if (record_) return record_.descriptor().field(record_.data(), index);
        detail::FieldView field{detail::viewScalar(dynamic_[index])};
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
        if (!record_) {
            auto owner = std::get<detail::ObjectValue>(dynamic_.at(index));
            const auto* original = owner.view();
            std::shared_ptr<void> copy(initial.coordinates->copy(initial.address), initial.coordinates->destroy);
            initial.coordinates->write(copy.get(), coords);
            auto* address = copy.get();
            dynamic_[index] = detail::ObjectValue::make(address, original->type,
                std::make_pair(std::move(owner), std::move(copy)), true, initial.coordinates);
            return;
        }
        const auto writable = record_.descriptor().field(record_.writable(), index);
        writable.coordinates->write(const_cast<void*>(writable.address), coords);
    }
    ParameterValue at(std::size_t index) const {
        if (!record_) return dynamic_.at(index);
        if (index >= size()) throw std::out_of_range("module argument index");
        const auto field = record_.descriptor().field(record_.data(), index);
        if (field.type) return detail::ObjectValue::make(field.address, field.type, record_.owner(), true, field.coordinates);
        return detail::readScalar(field.scalar);
    }
    void set(std::size_t index, const ParameterValue& value) {
        if (!record_) dynamic_.at(index) = value;
        else {
            if (index >= size()) throw std::out_of_range("module argument index");
            record_.descriptor().write(record_.writable(), index, detail::viewScalar(value));
        }
    }
    void push_back(const ParameterValue& value) { materialize(); dynamic_.push_back(value); }
    void insert(Iterator it, const ParameterValue& value) {
        const auto index = it - begin();
        materialize();
        dynamic_.insert(dynamic_.begin() + index, value);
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
    void materialize() {
        if (record_) {
            std::vector<ParameterValue> values(begin(), end());
            dynamic_.swap(values);
            record_ = {};
        }
    }
    Record record_;
    std::vector<ParameterValue> dynamic_;
};

class ParamModule : public core::ParamModuleWithArguments<ParameterValue, NativeArguments> {
    using Base = core::ParamModuleWithArguments<ParameterValue, NativeArguments>;
public:
    using Base::Base;
    class FieldReference {
    public:
        FieldReference(ParamModule& module, std::size_t index) : module_(module), index_(index) {}
        operator ParameterValue() const { return module_.getParameterList().at(index_); }
        FieldReference& operator=(const ParameterValue& value) {
            module_.setAt(index_, value);
            return *this;
        }
        FieldReference& operator=(const FieldReference& field) { return *this = ParameterValue(field); }
    private:
        ParamModule& module_;
        std::size_t index_;
    };
    FieldReference getAt(std::size_t index) {
        if (index >= size()) throw std::out_of_range("module argument index");
        return {*this, index};
    }
    ParameterValue getAt(std::size_t index) const { return getParameterList().at(index); }
    void setAt(std::size_t index, const ParameterValue& value) { __args().set(index, value); }
    ParameterValue getParameter(const std::string& name) const { return getAt(getValidParameterPosition(name)); }
    void setParameter(const std::string& name, const ParameterValue& value) {
        setAt(getValidParameterPosition(name), value);
    }
};
using MatchModule = ParamModule;
} // namespace lpy::cpp
