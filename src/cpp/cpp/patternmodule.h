// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/patternmodule.h"

LPY_BEGIN_NAMESPACE
namespace cpp {

using core::PatternVariable;

template<class Variable, class Access>
using BasicPatternModule = core::PatternModule<core::AbstractParamModule<Variable>, Access>;

} // namespace cpp
LPY_END_NAMESPACE
