// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/patternstring.h"
#include <deque>

LPY_BEGIN_NAMESPACE
namespace cpp {

template<class PatternModule>
using PatternString = core::PatternString<std::deque<PatternModule>>;

} // namespace cpp
LPY_END_NAMESPACE
