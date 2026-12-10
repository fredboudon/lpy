// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpp/lsysrule.h"

#include <cassert>
#include <type_traits>

namespace {
using LPY(cpp::LsysRule);
using LPY(cpp::MatchArguments);
using LPY(cpp::MatchModule);
using LPY(cpp::MatchValue);
using LPY(cpp::MatchingEngine);
using LPY(cpp::ModuleString);
using LPY(cpp::PatternArgument);
using LPY(cpp::PatternModule);
using LPY(cpp::PatternValue);
using PatternString = PatternArgument::Subpattern;

std::int64_t number(const PatternValue& value) { return std::get<std::int64_t>(value); }
std::int64_t firstArgument(const LPY(core::ParamModule)& module)
{
    return number(module.readArguments<MatchModule::ParameterList>().at(0));
}
std::int64_t capture(const MatchValue& value) { return number(std::get<PatternValue>(value.value)); }

MatchModule numbered(const char* name, std::int64_t value)
{
    MatchModule module(name);
    module.append(value);
    return module;
}

PatternString pattern(const char* name, const char* variable)
{
    PatternModule module(name);
    module.append(PatternArgument::capture(variable));
    return {module};
}

void match_and_apply_contexts()
{
    LsysRule::Patterns patterns;
    patterns.left = pattern("RuleLeft", "left");
    patterns.predecessor = pattern("RuleSource", "value");
    patterns.right = pattern("RuleRight", "right");
    LsysRule rule(std::move(patterns), [](const MatchArguments& arguments) {
        return ModuleString{numbered("RuleOutput", capture(arguments[0]) * 100 + capture(arguments[1]) * 10 + capture(arguments[2]))};
    }, 7, 3);
    assert(rule.getId() == 7 && rule.getGroupId() == 3 && rule.nbContexts() == 2);
    assert((rule.formalParameters() == std::vector<std::string>{"left", "value", "right"}));
    const ModuleString source{numbered("RuleLeft", 1), numbered("RuleSource", 2), numbered("RuleRight", 3)};
    for (const auto direction : {LPY(core::eForward), LPY(core::eBackward)}) {
        const auto result = rule.process(source, direction);
        assert(result.size() == 3 && result[1].name() == "RuleOutput" && firstArgument(result[1]) == 123);
    }
}

void match_derived_contexts()
{
    LsysRule::Patterns forward;
    forward.newLeft = pattern("RuleAnchor", "anchor");
    forward.predecessor = pattern("RuleSource", "value");
    LsysRule forwardRule(std::move(forward), [](const MatchArguments& arguments) {
        return ModuleString{numbered("RuleOutput", capture(arguments[0]) * 10 + capture(arguments[1]))};
    });
    const auto first = numbered("RuleAnchor", 1);
    const auto second = numbered("RuleSource", 2);
    auto produced = forwardRule.process({first, second});
    assert(forwardRule.forwardCompatible() && !forwardRule.backwardCompatible());
    assert(produced.size() == 2 && firstArgument(produced.back()) == 12);

    LsysRule::Patterns backward;
    backward.predecessor = pattern("RuleSource", "value");
    backward.newRight = pattern("RuleAnchor", "anchor");
    LsysRule backwardRule(std::move(backward), [](const MatchArguments& arguments) {
        return ModuleString{numbered("RuleOutput", capture(arguments[0]) * 10 + capture(arguments[1]))};
    });
    assert(!backwardRule.forwardCompatible() && backwardRule.backwardCompatible());
    for (const auto mode : {MatchingEngine::eString, MatchingEngine::eAxialTree, MatchingEngine::eMScaleAxialTree}) {
        MatchingEngine::setStringMatchingMethod(mode);
        produced = backwardRule.process({second, first}, LPY(core::eBackward));
        assert(produced.size() == 2 && firstArgument(produced.front()) == 21);
    }
    MatchingEngine::setStringMatchingMethod(MatchingEngine::eDefaultStringMatching);
}

void distinguish_decline_from_empty_production()
{
    LsysRule rule(pattern("RuleSource", "value"), [](const MatchArguments& arguments) -> std::optional<ModuleString> {
        if (capture(arguments[0]) == 0) return std::nullopt;
        return ModuleString{};
    });
    const ModuleString source{numbered("RuleSource", 0), numbered("RuleSource", 1)};
    for (const auto direction : {LPY(core::eForward), LPY(core::eBackward)}) {
        const auto result = rule.process(source, direction);
        assert(result.size() == 1 && result.front() == source.front());
    }
    bool applied = true;
    assert(rule.apply({MatchValue{PatternValue{std::int64_t{0}}}}, &applied).empty() && !applied);
    assert(rule.apply({MatchValue{PatternValue{std::int64_t{1}}}}, &applied).empty() && applied);
}
} // namespace

int main()
{
    static_assert(std::is_abstract_v<LPY(core::LsysRule)<LPY(cpp::detail::RuleBackend)>>);
    match_and_apply_contexts();
    match_derived_contexts();
    distinguish_decline_from_empty_production();
}
