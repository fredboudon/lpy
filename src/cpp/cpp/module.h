// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/module.h"
#include "moduleclass.h"

LPY_BEGIN_NAMESPACE
namespace cpp {

struct ModuleTraits {
    struct Identity {
        std::string name;
        core::ModuleKind kind = core::ModuleKind::Symbol;
        ModuleClassPtr type;
    };

    static const std::string& name(const Identity& identity) {
        return identity.type ? identity.type->name : identity.name;
    }
    static bool same(const Identity& lhs, const Identity& rhs) {
        return lhs.type || rhs.type ? lhs.type == rhs.type : lhs.name == rhs.name;
    }
    static bool is(const Identity& identity, core::ModuleKind kind) {
        return (identity.type ? identity.type->kind() : identity.kind) == kind;
    }
};

class Module : public core::Module<ModuleTraits> {
    using Base = core::Module<ModuleTraits>;
public:
    explicit Module(std::string name, core::ModuleKind kind = core::ModuleKind::Symbol)
        : Base({std::move(name), kind, {}}) {}
    explicit Module(ModuleClassPtr type) : Base({{}, core::ModuleKind::Symbol, std::move(type)}) {}

    const ModuleClassPtr& getClass() const { return identity().type; }
    int scale() const { return getClass() ? getClass()->getScale() : ModuleClass::DEFAULT_SCALE; }
};

template<class Parameter>
using BasicParamModule = core::AbstractParamModule<Parameter, Module>;

using ParamModule = BasicParamModule<double>;

} // namespace cpp
LPY_END_NAMESPACE
