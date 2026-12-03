// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpp/patternmodule.h"

#include <cassert>

namespace {

struct NativePattern;

struct NativeVariable : LPY(cpp::PatternVariable) {
    using PatternVariable::PatternVariable;
    std::shared_ptr<NativePattern> pattern;
    LPY(core::ModuleClassPtr) capturedClass;
};

struct NativeAccess {
    static const NativePattern* subpattern(const NativeVariable& variable) { return variable.pattern.get(); }
    static NativePattern* subpattern(NativeVariable& variable) { return variable.pattern.get(); }
    static std::optional<std::size_t> capturedClassId(const NativeVariable& variable) {
        if (variable.capturedClass) return variable.capturedClass->getId();
        return std::nullopt;
    }
};

using NativePatternBase = LPY(cpp::BasicPatternModule)<NativeVariable, NativeAccess>;

struct NativePattern : NativePatternBase {
    using NativePatternBase::NativePatternBase;
};

} // namespace

int main()
{
    using Names = std::vector<std::string>;
    using Ids = std::vector<std::size_t>;

    auto first = std::make_shared<NativePattern>("A");
    first->append(NativeVariable("value"));
    first->append(NativeVariable("-"));
    first->append(NativeVariable("*rest"));

    auto second = std::make_shared<NativePattern>("B");
    second->append(NativeVariable("**keywords"));

    NativeVariable firstBranch;
    firstBranch.pattern = first;
    NativeVariable secondBranch;
    secondBranch.pattern = second;
    auto alternative = std::make_shared<NativePattern>("or");
    alternative->append(firstBranch);
    alternative->append(secondBranch);

    NativeVariable repeated;
    repeated.pattern = alternative;
    NativePattern repetition("x");
    repetition.append(repeated);
    repetition.append(secondBranch); // Only the first slot is a repetition subpattern.
    assert((repetition.getVarNames() == Names{"value", "rest", "keywords"}));
    assert(repetition.getVarNb() == 3);
    assert((repetition.getFirstClassId() == Ids{first->getClassId(), second->getClassId()}));
    assert(repetition.getLastClassId() == repetition.getFirstClassId());
    repetition.setUnnamedVariable(2);
    repetition.setUnnamedVariable(1);
    assert(first->getAt(2).name() == "*-");
    assert(second->getAt(0).name() == "**-");
    assert((repetition.getVarNames() == Names{"value"}));
    repetition.setUnnamedVariables();
    assert(repetition.getVarNames().empty() && repetition.getVarNb() == 0);

    NativePattern capture("$");
    capture.append(NativeVariable("captured"));
    NativeVariable target;
    target.capturedClass = first->getClass();
    capture.append(target);
    assert((capture.getVarNames() == Names{"captured"}));
    assert(capture.getVarNb() == 1);
    assert((capture.getFirstClassId() == Ids{first->getClassId()}));
}
