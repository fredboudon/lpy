// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/module.h"
#include "moduleclass.h"
#include <cstdint>
#include <string>
#include <variant>

LPY_BEGIN_NAMESPACE
namespace cpp {
using core::Module;

template<class Parameter>
using BasicParamModule = core::AbstractParamModule<Parameter>;

using ParameterValue = std::variant<bool, std::int64_t, std::uint64_t, double, std::string>;
using ParamModule = BasicParamModule<ParameterValue>;
using MatchModule = ParamModule;
} // namespace cpp
LPY_END_NAMESPACE
