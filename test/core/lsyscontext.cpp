// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpp/lsystem.h"

#include <cassert>
#include <type_traits>

namespace {
using LPY(cpp::LsysContext);
using LPY(cpp::LsysRule);
using LPY(cpp::Lsystem);
using LPY(cpp::MatchArguments);
using LPY(cpp::MatchModule);
using LPY(cpp::ModuleString);
using LPY(cpp::PatternArgument);
using LPY(cpp::PatternModule);
using LPY(cpp::PatternValue);
using LPY(core::ModuleClassTable);

void restore_scoped_modules_and_aliases()
{
    auto& classes = ModuleClassTable::get();
    LsysContext outer;
    const auto first = outer.declare("ContextFirst", {"weight"});
    outer.declareAlias("ContextAlias", first);
    LsysContext inner;
    const auto second = inner.declare("ContextSecond");
    inner.declareAlias("ContextAlias", second);
    assert(!classes.find("ContextFirst") && !classes.find("ContextAlias"));
    outer.makeCurrent();
    assert(LsysContext::current() == &outer);
    assert(classes.find("ContextAlias") == first && first->getParameterPosition("weight") == 0);
    {
        LPY(core::ContextMaintainer)<LsysContext> scope(&inner);
        assert(LsysContext::activeContext() == &inner && !classes.find("ContextFirst"));
        assert(classes.find("ContextAlias") == second);
    }
    assert(LsysContext::current() == &outer && classes.find("ContextAlias") == first);
    outer.done();
    assert(!LsysContext::activeContext() && !classes.find("ContextAlias"));

    {
        const auto temporary = std::make_unique<LsysContext>();
        temporary->makeCurrent();
        inner.makeCurrent();
    }
    assert(LsysContext::current() == &inner);
    inner.done();
    assert(!LsysContext::activeContext());
}

MatchModule numbered(const char* name, std::int64_t value)
{
    MatchModule module(name);
    module.append(value);
    return module;
}

void execute_rules_in_the_system_context()
{
    Lsystem system;
    system.context().backward();
    system.context().useGroup(1);
    system.context().setBracketMappingOptimLevel(2);
    system.setAxiom({numbered("ContextSource", 1), numbered("ContextSource", 2)});
    PatternModule source("ContextSource");
    source.append(PatternArgument::capture("value"));
    system.addProductionRule(LsysRule({source}, [&](const MatchArguments& arguments) -> std::optional<ModuleString> {
        auto* context = LsysContext::current();
        assert(context == &system.context() && context->getIterationNb() == 1);
        const auto value = std::get<std::int64_t>(std::get<PatternValue>(arguments.front().value));
        LPY(cpp::nproduce)(ModuleString{numbered("ContextBefore", value)});
        if (value == 1) return std::nullopt;
        context->stop();
        return ModuleString{numbered("ContextAfter", value)};
    }), 1);
    assert((system.derive(3) == ModuleString{numbered("ContextBefore", 1), numbered("ContextBefore", 2),
                                            numbered("ContextAfter", 2)}));
    assert(!LsysContext::activeContext() && system.context().get_nproduction().empty());
    assert(!system.context().isEarlyReturnEnabled() && system.context().getIterationNb() == 1);
}

void use_the_context_for_axiom_decomposition()
{
    Lsystem system;
    system.addDecompositionRule(LsysRule({PatternModule("ContextSeed")}, [&](const MatchArguments&) {
        assert(LsysContext::current() == &system.context());
        return ModuleString{MatchModule("ContextGrown")};
    }));
    system.context().enableAxiomDecomposition(true);
    system.setAxiom({MatchModule("ContextSeed")});
    assert((system.getAxiom() == ModuleString{MatchModule("ContextGrown")}));
    assert(!LsysContext::activeContext());
}
} // namespace

int main()
{
    static_assert(std::is_abstract_v<LPY(core::LsysContext)>);
    restore_scoped_modules_and_aliases();
    execute_rules_in_the_system_context();
    use_the_context_for_axiom_decomposition();
}
