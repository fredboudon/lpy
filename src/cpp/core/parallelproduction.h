// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "global.h"
#include <cstddef>
#include <functional>

namespace lpy::core {

// The caller processes one task. The others finish before this function returns or throws.
LPY_API void runProductionTasks(std::size_t count, const std::function<void(std::size_t)>& task);

} // namespace lpy::core
