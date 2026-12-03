// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/module.h"
#include "moduleclass.h"

LPY_BEGIN_NAMESPACE
namespace cpp {
using core::Module;

template<class Parameter>
using BasicParamModule = core::AbstractParamModule<Parameter>;

using ParamModule = BasicParamModule<double>;
} // namespace cpp
LPY_END_NAMESPACE
