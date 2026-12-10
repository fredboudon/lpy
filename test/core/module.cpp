// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpp/axialtree.h"
#include "cpp/patternmodule.h"

#include <cassert>
#include <cstdint>
#include <string>
#include <type_traits>
#include <variant>

int main()
{
    using LPY(core::ModuleKind);
    using LPY(cpp::Module);
    using LPY(cpp::ParamModule);
    static_assert(std::is_same_v<Module, LPY(core::Module)>);
    static_assert(std::is_base_of_v<LPY(core::ParamModule), ParamModule>);

    using Tree = LPY(core::AxialTree);
    using NativeTree = LPY(cpp::AxialTree);
    static_assert(std::is_base_of_v<Tree, NativeTree>);
    static_assert(std::is_same_v<Tree::value_type, LPY(core::ParamModule)>);
    static_assert(!std::is_base_of_v<Tree, LPY(cpp::PatternString)>);

    const Module open("[", ModuleKind::LeftBracket);
    const Module close("=]", ModuleKind::ExactRightBracket);
    assert(open.isBracket() && open.isLeftBracket());
    assert(close.isBracket() && close.isExactRightBracket() && !close.isRightBracket());
    assert(Module("?Position").isRequest());
    assert(Module("None", ModuleKind::None).isNull());

    ParamModule original("A");
    original.append(2.0);
    auto copy = original;
    assert(copy == original && &copy.getParameterList() == &original.getParameterList());
    copy.prepend(1.0);
    copy.getAt(1) = 3.0;
    assert(copy.sameName(original) && copy != original);
    assert(original.size() == 1 && std::get<double>(original.getParameterList().front()) == 2.0);
    assert(copy.size() == 2 && std::get<double>(copy.getParameterList().front()) == 1.0);
    copy.delAt(0);
    copy.setAt(0, 2.0);
    assert(copy == original);

    LPY(core::ParamModule) shared = original;
    assert(shared == original);
    shared.delAt(0);
    assert(shared.empty() && original.size() == 1);

    using Argument = std::variant<std::int64_t, double, std::string>;
    using MixedModule = LPY(cpp::BasicParamModule)<Argument>;
    constexpr std::int64_t largeInteger = 9007199254740993;
    MixedModule mixed("Segment");
    mixed.append(largeInteger);
    mixed.append(1.5);
    mixed.append(std::string("stem"));
    auto mixedCopy = mixed;
    assert(mixedCopy == mixed);
    mixedCopy.setAt(2, std::string("leaf"));
    assert(mixedCopy != mixed);
    assert(std::get<std::int64_t>(mixed.getParameterList()[0]) == largeInteger);
    assert(std::get<double>(mixed.getParameterList()[1]) == 1.5);
    assert(std::get<std::string>(mixed.getParameterList()[2]) == "stem");
    assert(std::get<std::string>(mixedCopy.getParameterList()[2]) == "leaf");

    original.getClass()->setParameterNames({"length", "weight"});
    assert(original.getParameterPosition("length") == 0);
    try {
        original.getParameter("weight");
        assert(false);
    } catch (const std::out_of_range&) {}

    original.append(4.0);
    original.prepend(99.0);
    assert(original.hasParameter("weight"));
    assert(original.getParameterPosition("length") == 1);
    assert(original.getParameterPosition("unknown") == LPY(core::ModuleClass)::NOPOS);
    original.setParameter("weight", 5.0);
    assert(std::get<double>(original.getParameter("weight")) == 5.0);
    std::size_t visited = 0;
    original.forEachNamedParameter([&](const std::string& name, const ParamModule::ParameterType& value) {
        assert(name == "weight" && std::get<double>(value) == 5.0);
        ++visited;
    }, 1);
    assert(visited == 1);
}
