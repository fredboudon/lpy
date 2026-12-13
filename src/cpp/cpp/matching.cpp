// SPDX-License-Identifier: GPL-2.0-or-later
#include "matching.h"

namespace lpy::core::detail {

using NativeDefaults = MatchingDefaults<cpp::detail::MatchingBackend>;

std::atomic<MatchingModes::eModuleMatchingMethod> NativeDefaults::moduleMethod{MatchingModes::eDefaultModuleMatching};
std::atomic<MatchingModes::eStringMatchingMethod> NativeDefaults::stringMethod{MatchingModes::eDefaultStringMatching};
std::atomic<bool> NativeDefaults::inheritance{false};

} // namespace lpy::core::detail
