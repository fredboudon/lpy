// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/patternstring.h"
#include "../core/axialtree.h"

namespace lpy::cpp {

class PatternModule;
using PatternString = core::PatternString<core::AxialTree<PatternModule>>;

} // namespace lpy::cpp
