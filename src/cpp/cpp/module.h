// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/module.h"

LPY_BEGIN_NAMESPACE
namespace cpp {

struct ModuleTraits {
    struct Identity {
        std::string name;
        core::ModuleKind kind = core::ModuleKind::Symbol;
    };

    static const std::string& name(const Identity& identity) { return identity.name; }
    static bool same(const Identity& lhs, const Identity& rhs) { return lhs.name == rhs.name; }
    static bool is(const Identity& identity, core::ModuleKind kind) { return identity.kind == kind; }
};

class Module : public core::Module<ModuleTraits> {
    using Base = core::Module<ModuleTraits>;
public:
    explicit Module(std::string name, core::ModuleKind kind = core::ModuleKind::Symbol)
        : Base({std::move(name), kind}) {}
};

template<class Parameter>
using BasicParamModule = core::AbstractParamModule<Parameter, Module>;

using ParamModule = BasicParamModule<double>;

} // namespace cpp
LPY_END_NAMESPACE
