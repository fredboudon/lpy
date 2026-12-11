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
    using RulePtrSet = RuleIndex::Candidates;
    RulePtrMap() = default;
    explicit RulePtrMap(const RulePtrSet& rules, eDirection direction = eForward)
        : index_(rules, direction, Rule::Matching::isInheritanceModuleMatchingActivated()),
          size_(rules.size()), mixed_(std::any_of(rules.begin(), rules.end(), [](const LsysRule* rule) {
              return dynamic_cast<const Rule*>(rule) == nullptr;
          })), parallelizable_(!mixed_ && !rules.empty() &&
              std::all_of(rules.begin(), rules.end(), [](const LsysRule* rule) {
                  return rule->supportsParallelProduction();
              })) {}

    bool hasForeignRules() const { return mixed_; }
    bool supportsParallelProduction() const { return parallelizable_; }

    template<bool Mixed, class Predicate, class Foreign>
    bool anyCandidate(std::size_t classId, Predicate matches, Foreign foreign) const {
        if constexpr (Mixed) {
            for (const auto* rule : index_[classId]) {
                const auto* local = dynamic_cast<const Rule*>(rule);
                if (local ? matches(*local) : foreign(*rule)) return true;
            }
            return false;
        }
        for (const auto* rule : index_[classId])
            if (matches(static_cast<const Rule&>(*rule))) return true;
        return false;
    }

    bool empty() const { return size_ == 0; }
    std::size_t size() const { return size_; }

private:
    RuleIndex index_;
    std::size_t size_ = 0;
    bool mixed_ = false;
    bool parallelizable_ = false;
};

} // namespace lpy::core
