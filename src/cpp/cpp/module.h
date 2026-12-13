// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "nativearguments.h"

namespace lpy::cpp {
using core::Module;

template<class Parameter>
using BasicParamModule = core::ParamModuleWithArguments<Parameter>;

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
