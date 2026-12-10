// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/module.h"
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
}

template<class Parameter>
using BasicParamModule = core::ParamModuleWithArguments<Parameter>;

using ParameterValue = std::variant<bool, std::int64_t, std::uint64_t, double, std::string, detail::ObjectValue>;
using ParamModule = BasicParamModule<ParameterValue>;
using MatchModule = ParamModule;
} // namespace lpy::cpp
