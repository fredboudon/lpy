// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpp/patternmodule.h"

#include <cassert>

int main()
{
    using LPY(cpp::PatternArgument);
    using LPY(cpp::PatternModule);
    using PatternString = PatternArgument::Subpattern;
    using Names = std::vector<std::string>;
    using Ids = std::vector<std::size_t>;

    PatternModule a("A");
    a.append(PatternArgument::capture("value"));
    a.append(PatternArgument::capture("-"));
    a.append(PatternArgument::capture("*rest"));
    PatternModule c("C");
    c.append(PatternArgument::capture("edge"));
    const PatternString first{a, c};
    assert(first.str() == "AC");
    assert(first.repr() == "PatternString(AC)");

    PatternModule b("B");
    constexpr std::int64_t signedValue = 9007199254740993;
    constexpr std::uint64_t unsignedValue = 18446744073709551615ULL;
    b.append(PatternArgument::literal(signedValue));
    b.append(PatternArgument::literal(unsignedValue));
    b.append(PatternArgument::literal(1.25));
    b.append(PatternArgument::literal(true));
    b.append(PatternArgument::literal(std::string("leaf")));
    b.append(PatternArgument::capture("**keywords"));
    assert(b.getVarNb() == 1 && b.getAt(0).getCapture() == nullptr);
    assert(std::get<std::int64_t>(*b.getAt(0).getValue()) == signedValue);
    assert(std::get<std::uint64_t>(*b.getAt(1).getValue()) == unsignedValue);
    assert(std::get<double>(*b.getAt(2).getValue()) == 1.25);
    assert(std::get<bool>(*b.getAt(3).getValue()));
    assert(std::get<std::string>(*b.getAt(4).getValue()) == "leaf");
    assert(!(PatternArgument::literal(std::int64_t{1}) == PatternArgument::literal(1.0)));

    PatternModule alternative("or");
    alternative.append(PatternArgument::subpattern(first));
    alternative.append(PatternArgument::subpattern({b}));
    assert(PatternArgument::subpattern(first) == PatternArgument::subpattern({a, c}));

    PatternModule repetition("x");
    repetition.append(PatternArgument::subpattern({alternative}));
    repetition.append(PatternArgument::literal(std::int64_t{1}));
    repetition.append(PatternArgument::literal(std::int64_t{3}));
    assert((repetition.getVarNames() == Names{"value", "rest", "edge", "keywords"}));
    assert(repetition.getVarNb() == 4);
    assert((repetition.getFirstClassId() == Ids{a.getClassId(), b.getClassId()}));
    assert((repetition.getLastClassId() == Ids{c.getClassId(), b.getClassId()}));
    auto copy = repetition;
    copy.setUnnamedVariable(3);
    copy.setUnnamedVariable(2);
    copy.setUnnamedVariable(1);
    assert((copy.getVarNames() == Names{"value"}));
    assert(repetition.getVarNb() == 4);
    const auto& nested = copy.getAt(0).getSubpattern()->front();
    assert(nested.getAt(0).getSubpattern()->front().getAt(2).getCapture()->name() == "*-");
    assert(nested.getAt(0).getSubpattern()->back().getAt(0).getCapture()->name() == "-");
    assert(nested.getAt(1).getSubpattern()->front().getAt(5).getCapture()->name() == "**-");
    copy.setUnnamedVariables();
    assert(copy.getVarNames().empty() && copy.getVarNb() == 0);

    PatternModule capture("$");
    capture.append(PatternArgument::capture("captured"));
    capture.append(PatternArgument::moduleClass(a.getClass()));
    assert(capture.getAt(1).getModuleClass() == a.getClass());
    assert((capture.getVarNames() == Names{"captured"}));
    assert(capture.getVarNb() == 1);
    assert((capture.getFirstClassId() == Ids{a.getClassId()}));

    PatternString empty;
    empty.setUnnamedVariable(0);
    assert(empty.getVarNb() == 0 && empty.getVarNames().empty());
    assert(empty.getFirstClassId().empty() && empty.getLastClassId().empty());
}
