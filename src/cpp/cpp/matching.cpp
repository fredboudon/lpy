// SPDX-License-Identifier: GPL-2.0-or-later
#include "matching.h"

namespace lpy::core {

template<>
std::atomic<MatchingModes::eModuleMatchingMethod>
    MatchingEngine<cpp::detail::MatchingBackend>::moduleMethod_{MatchingModes::eDefaultModuleMatching};
template<>
std::atomic<MatchingModes::eStringMatchingMethod>
    MatchingEngine<cpp::detail::MatchingBackend>::stringMethod_{MatchingModes::eDefaultStringMatching};
template<>
std::atomic<bool> MatchingEngine<cpp::detail::MatchingBackend>::inheritance_{false};

} // namespace lpy::core
