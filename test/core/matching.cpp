// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpp/matching.h"

#include <cassert>

namespace {
using LPY(cpp::MatchArguments);
using LPY(cpp::MatchModule);
using LPY(cpp::MatchValue);
using LPY(cpp::MatchingEngine);
using LPY(cpp::ModuleFilter);
using LPY(core::AxialTree);
using LPY(cpp::PatternArgument);
using LPY(cpp::PatternModule);
using LPY(cpp::PatternValue);
using PatternString = PatternArgument::Subpattern;

std::int64_t integer(const MatchValue& value)
{
    return std::get<std::int64_t>(std::get<PatternValue>(value.value));
}

MatchModule numbered(const char* name, std::int64_t value)
{
    MatchModule module(name);
    module.append(value);
    return module;
}

PatternModule namedCapture(const char* name, const char* capture)
{
    PatternModule pattern(name);
    pattern.append(PatternArgument::capture(capture));
    return pattern;
}

void matchParameters()
{
    MatchModule module = numbered("Branch", 1);
    module.append(std::string("leaf"));
    module.append(std::int64_t{3});
    module.getClass()->setParameterNames({"weight"});
    PatternModule pattern("Branch");
    pattern.append(PatternArgument::literal(std::int64_t{1}));
    pattern.append(PatternArgument::capture("*rest"));
    pattern.append(PatternArgument::capture("**kwds"));

    MatchArguments captures;
    const LPY(core::ParamModule) stored = module;
    assert(MatchingEngine::module_match(stored, pattern, captures));
    assert(captures.size() == 2);
    const auto& rest = std::get<MatchValue::List>(captures[0].value);
    assert(rest.size() == 1 && std::get<std::string>(std::get<PatternValue>(rest[0].value)) == "leaf");
    assert(integer(std::get<MatchValue::Keywords>(captures[1].value).at("weight")) == 3);

    module.setAt(0, 1.0);
    assert(!MatchingEngine::module_match(module, pattern, captures));
    assert(captures.size() == 2);
    captures.clear();
    assert(MatchingEngine::module_match(module, pattern, captures, MatchingEngine::eMWithStar));
    assert(captures.size() == 3);
    captures.clear();
    assert(MatchingEngine::module_match(module, pattern, captures, MatchingEngine::eMSimple));
    assert(captures.size() == 3);

    auto base = MatchModule("Organ");
    module.getClass()->setBases({base.getClass()});
    assert(!MatchingEngine::compatible_classes(module.getClass(), base.getClass()));
    MatchingEngine::setInheritanceModuleMatchingActivated(true);
    assert(MatchingEngine::compatible_classes(module.getClass(), base.getClass()));
    MatchingEngine::setInheritanceModuleMatchingActivated(false);
}

void matchArgumentErrors()
{
    const LPY(core::ParamModule) stored = numbered("A", 1);
    PatternModule pattern("A");
    pattern.append(PatternArgument::constrainedCapture("x", [](const MatchValue&) -> bool {
        throw std::domain_error("constraint failed");
    }));
    MatchArguments captures{MatchValue{PatternValue{std::int64_t{7}}}};
    try {
        MatchingEngine::module_match(stored, pattern, captures);
        assert(false);
    } catch (const std::domain_error& error) {
        assert(std::string(error.what()) == "constraint failed");
    }

    LPY(core::ParamModuleWithArguments)<double> otherLayout("A");
    otherLayout.append(1.0);
    try {
        MatchingEngine::module_match(otherLayout, pattern, captures);
        assert(false);
    } catch (const std::invalid_argument& error) {
        assert(std::string(error.what()) == "Cannot convert module argument to a C++ pattern value");
    }
    assert(captures.size() == 1 && integer(captures.front()) == 7);
}

void matchSubpatterns()
{
    const auto a = namedCapture("A", "value");
    const auto b = namedCapture("B", "other");
    PatternModule many("x");
    many.append(PatternArgument::subpattern({a}));
    many.append(PatternArgument::literal(std::int64_t{2}));
    const auto c = namedCapture("C", "tail");
    const PatternString pattern{many, c};
    const AxialTree source{numbered("A", 1), numbered("A", 2), numbered("C", 3)};
    auto next = source.end();
    auto matched = source.end();
    MatchArguments captures;
    assert(MatchingEngine::match(source.begin(), source.begin(), source.end(), pattern.begin(), pattern.end(),
                                 next, matched, nullptr, captures));
    assert(next == source.end() && matched == source.end() - 1);
    assert(captures.size() == 2 && integer(captures[1]) == 3);
    auto values = std::get<MatchValue::List>(captures[0].value);
    assert(values.size() == 2 && integer(values[0]) == 1 && integer(values[1]) == 2);
    captures.clear();
    assert(MatchingEngine::reverse_match(source.end() - 1, source.begin(), source.end(),
                                         pattern.rbegin(), pattern.rend(), next, nullptr, captures));
    assert(captures.size() == 2 && integer(captures[1]) == 3);
    values = std::get<MatchValue::List>(captures[0].value);
    assert(values.size() == 2 && integer(values[0]) == 1 && integer(values[1]) == 2);

    PatternModule either("or");
    either.append(PatternArgument::subpattern({b}));
    either.append(PatternArgument::subpattern({a}));
    const PatternString alternatives{either};
    assert(MatchingEngine::match(source.begin(), source.begin(), source.end(), alternatives.begin(), alternatives.end(),
                                 next, matched, nullptr, captures));
    assert(next == source.begin() + 1);
    assert(captures.size() == 2 && std::holds_alternative<std::monostate>(captures[0].value));
    assert(integer(captures[1]) == 1);

    PatternModule optional("x");
    optional.append(PatternArgument::subpattern({a}));
    const PatternString nullable{optional};
    assert(MatchingEngine::match(source.end(), source.begin(), source.end(), nullable.begin(), nullable.end(),
                                 next, matched, nullptr, captures));
    assert(next == source.end());
    assert(captures.size() == 1 && std::get<MatchValue::List>(captures[0].value).empty());
}

void matchAxialContext()
{
    AxialTree source{numbered("A", 1), MatchModule("["), numbered("B", 2), MatchModule("]"), numbered("C", 3)};
    const PatternString right{namedCapture("C", "right")};
    const PatternString left{namedCapture("A", "left")};
    auto next = source.cend();
    auto matched = source.cbegin();
    MatchingEngine::IteratorMap map;
    MatchArguments captures;
    assert(MatchingEngine::right_match(source.cbegin(), source.cbegin(), source.cend(), right.begin(), right.end(),
                                       matched, next, nullptr, captures, &map));
    assert(captures.size() == 1 && integer(captures[0]) == 3);
    assert(MatchingEngine::left_match(source.cend() - 1, source.cbegin(), source.cend(), left.rbegin(), left.rend(),
                                      next, nullptr, captures, &map));
    assert(captures.size() == 1 && integer(captures[0]) == 1);

    PatternModule moduleCapture("$");
    moduleCapture.append(PatternArgument::capture("branch"));
    moduleCapture.append(PatternArgument::moduleClass(source.back().getClass()));
    PatternModule iteratorCapture("?I");
    iteratorCapture.append(PatternArgument::capture("position"));
    const PatternString special{iteratorCapture, moduleCapture};
    matched = source.cbegin();
    assert(MatchingEngine::right_match(source.cend() - 1, source.cbegin(), source.cend(), special.begin(), special.end(),
                                       matched, next, nullptr, captures));
    assert(captures.size() == 2);
    assert(std::get<LPY(cpp::IteratorCapture)>(captures[0].value).position == 4);
    assert(std::get<MatchModule>(captures[1].value).sameName(source.back()));
    source.clear();
    const auto& suffix = *std::get<LPY(cpp::IteratorCapture)>(captures[0].value).remaining;
    assert(suffix.size() == 1 && suffix.front().name() == "C");
    const auto& args = suffix.front().readArguments<MatchModule::ParameterList>();
    assert(std::get<std::int64_t>(args.at(0)) == 3);
}

void matchFilteredAndScaledContext()
{
    const AxialTree source{numbered("A", 1), numbered("B", 2), numbered("C", 3)};
    const PatternString left{namedCapture("A", "left")};
    const PatternString right{namedCapture("C", "right")};
    struct IgnoreB : ModuleFilter {
        bool isIgnored(const LPY(core::Module)& module) const override { return module.name() == "B"; }
    } filter;
    auto next = source.end();
    auto matched = source.begin();
    MatchArguments captures;
    assert(MatchingEngine::right_match(source.begin(), source.begin(), source.end(), right.begin(), right.end(),
                                       matched, next, &filter, captures));
    assert(captures.size() == 1 && integer(captures[0]) == 3);

    source[0].getClass()->setScale(1);
    source[1].getClass()->setScale(2);
    source[2].getClass()->setScale(1);
    for (const auto mode : {MatchingEngine::eMScaleAxialTree, MatchingEngine::eMLevelAxialTree}) {
        MatchingEngine::setStringMatchingMethod(mode);
        matched = source.begin();
        assert(MatchingEngine::right_match(source.begin(), source.begin(), source.end(), right.begin(), right.end(),
                                           matched, next, nullptr, captures));
        assert(captures.size() == 1 && integer(captures[0]) == 3);
        assert(MatchingEngine::left_match(source.end() - 1, source.begin(), source.end(), left.rbegin(), left.rend(),
                                          next, nullptr, captures));
        assert(captures.size() == 1 && integer(captures[0]) == 1);
    }
    MatchingEngine::setStringMatchingMethod(MatchingEngine::eDefaultStringMatching);
}
} // namespace

int main()
{
    matchParameters();
    matchArgumentErrors();
    matchSubpatterns();
    matchAxialContext();
    matchFilteredAndScaledContext();
}
