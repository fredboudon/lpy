// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsystem.h"
#include "../core/render/axialtree.h"
#include <algorithm>

namespace lpy::cpp {

Lsystem::Lsystem()
{
    core::render::initializeModuleClasses();
}

bool Lsystem::supportsParallelSource(const core::AxialTree& source) const
{
    return std::all_of(source.cbegin(), source.cend(), hasNativeOrAbsentArguments);
}

} // namespace lpy::cpp
