// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"

namespace lpy::core {

// Rules are borrowed and must outlive the index.
class RuleIndex {
public:
    using Candidates = std::vector<const LsysRule*>;
    RuleIndex() = default;

    LPY_API RuleIndex(const Candidates& rules, eDirection direction, bool inheritance);

    const Candidates& operator[](std::size_t id) const {
        return id < rulesByClass_.size() ? rulesByClass_[id] : defaults_;
    }

private:
    std::vector<Candidates> rulesByClass_;
    Candidates defaults_;
};

// Keep captures typed when executing candidates from a single backend.
template<class Rule>
class RulePtrMap {
public:
    using RulePtrSet = std::vector<const Rule*>;
    RulePtrMap() = default;
    explicit RulePtrMap(const RulePtrSet& rules, eDirection direction = eForward)
        : index_({rules.begin(), rules.end()}, direction, Rule::Matching::isInheritanceModuleMatchingActivated()),
          size_(rules.size()) {}

    template<class Predicate>
    bool anyCandidate(std::size_t classId, Predicate matches) const {
        // Only pointers from RulePtrSet can enter this private index.
        for (const auto* rule : index_[classId])
            if (matches(static_cast<const Rule&>(*rule))) return true;
        return false;
    }

    bool empty() const { return size_ == 0; }
    std::size_t size() const { return size_; }

private:
    RuleIndex index_;
    std::size_t size_ = 0;
};

} // namespace lpy::core
