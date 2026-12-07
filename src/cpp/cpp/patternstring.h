// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/patternstring.h"
#include "../core/axialtree.h"

LPY_BEGIN_NAMESPACE
namespace cpp {

class PatternModule;
using PatternString = core::PatternString<core::AxialTree<PatternModule>>;

} // namespace cpp
LPY_END_NAMESPACE
