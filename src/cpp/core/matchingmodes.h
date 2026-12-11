// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lpy_config.h"
#include <array>
#include <atomic>

namespace lpy::core {

struct MatchingModes {
    enum eModuleMatchingMethod {
        eMSimple, eMWithStar, eMWithStarNValueConstraint,
        eDefaultModuleMatching = eMWithStarNValueConstraint
    };
    enum eStringMatchingMethod {
        eString, eAxialTree, eMLevelAxialTree, eMScaleAxialTree,
        eDefaultStringMatching = eAxialTree
    };
};

class LsysContext;

// The active context supplies optional overrides shared by all matching
// engines, including foreign rules and native production workers.
class LPY_API MatchingOverrides {
    friend class LsysContext;
public:
    enum Setting { Module, Inheritance, String, Count };

    static int effective(Setting setting, int fallback) {
        const auto value = active_[setting].load(std::memory_order_relaxed);
        return value < 0 ? fallback : value;
    }

private:
    using Values = std::array<int, Count>;
    static constexpr Values defaults{-1, -1, -1};
    static void publish(const Values& values);
    static std::array<std::atomic<int>, Count> active_;
};

} // namespace lpy::core
