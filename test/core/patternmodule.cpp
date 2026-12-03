// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpp/patternmodule.h"
#include "cpp/patternstring.h"

#include <cassert>

namespace {

struct NativePatternString;

struct NativeVariable : LPY(cpp::PatternVariable) {
    using PatternVariable::PatternVariable;
    std::shared_ptr<NativePatternString> pattern;
    LPY(core::ModuleClassPtr) capturedClass;
};

struct NativeAccess {
    static const NativePatternString* subpattern(const NativeVariable& variable) { return variable.pattern.get(); }
    static NativePatternString* subpattern(NativeVariable& variable) { return variable.pattern.get(); }
    static std::optional<std::size_t> capturedClassId(const NativeVariable& variable) {
        if (variable.capturedClass) return variable.capturedClass->getId();
        return std::nullopt;
    }
};

using NativePattern = LPY(cpp::BasicPatternModule)<NativeVariable, NativeAccess>;
using NativePatternStringBase = LPY(cpp::PatternString)<NativePattern>;

struct NativePatternString : NativePatternStringBase {
    using NativePatternStringBase::NativePatternStringBase;
};

} // namespace

int main()
{
    using Names = std::vector<std::string>;
    using Ids = std::vector<std::size_t>;

    NativePattern a("A");
    a.append(NativeVariable("value"));
    a.append(NativeVariable("-"));
    a.append(NativeVariable("*rest"));
    NativePattern c("C");
    c.append(NativeVariable("edge"));
    auto first = std::make_shared<NativePatternString>(NativePatternString{a, c});
    assert(first->str() == "AC");
    assert(first->repr() == "PatternString(AC)");

    NativePattern b("B");
    b.append(NativeVariable("**keywords"));
    auto second = std::make_shared<NativePatternString>(NativePatternString{b});

    NativeVariable firstBranch;
    firstBranch.pattern = first;
    NativeVariable secondBranch;
    secondBranch.pattern = second;
    NativePattern alternative("or");
    alternative.append(firstBranch);
    alternative.append(secondBranch);

    NativeVariable repeated;
    repeated.pattern = std::make_shared<NativePatternString>(NativePatternString{alternative});
    NativePattern repetition("x");
    repetition.append(repeated);
    repetition.append(secondBranch); // Only the first slot is a repetition subpattern.
    assert((repetition.getVarNames() == Names{"value", "rest", "edge", "keywords"}));
    assert(repetition.getVarNb() == 4);
    assert((repetition.getFirstClassId() == Ids{a.getClassId(), b.getClassId()}));
    assert((repetition.getLastClassId() == Ids{c.getClassId(), b.getClassId()}));
    repetition.setUnnamedVariable(3);
    repetition.setUnnamedVariable(2);
    repetition.setUnnamedVariable(1);
    assert(first->front().getAt(2).name() == "*-");
    assert(first->back().getAt(0).name() == "-");
    assert(second->front().getAt(0).name() == "**-");
    assert((repetition.getVarNames() == Names{"value"}));
    repetition.setUnnamedVariables();
    assert(repetition.getVarNames().empty() && repetition.getVarNb() == 0);

    NativePattern capture("$");
    capture.append(NativeVariable("captured"));
    NativeVariable target;
    target.capturedClass = a.getClass();
    capture.append(target);
    assert((capture.getVarNames() == Names{"captured"}));
    assert(capture.getVarNb() == 1);
    assert((capture.getFirstClassId() == Ids{a.getClassId()}));

    NativePatternString empty;
    empty.setUnnamedVariable(0);
    assert(empty.getVarNb() == 0 && empty.getVarNames().empty());
    assert(empty.getFirstClassId().empty() && empty.getLastClassId().empty());
}
