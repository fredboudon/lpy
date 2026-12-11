// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ruleexecution.h"
#include "render/animation.h"
#include "render/interpretation.h"

namespace lpy::core {

// Host API for a typed backend. The backend supplies its context and may adapt hooks.
template<class Backend, class Rule>
class SystemExecution : public RuleExecution<Rule>,
                        public render::FrameExecution<Backend>,
                        public render::InterpretationExecution<Backend> {
    friend class render::FrameExecution<Backend>;
    friend class render::InterpretationExecution<Backend>;
    using Base = RuleExecution<Rule>;
    using Run = typename Base::DerivationRun;

public:
    LsysContext& executionContext() { return backend().backendContext(); }
    const LsysContext& executionContext() const { return backend().backendContext(); }
    void setGroup(std::size_t group) { executionContext().useGroup(group); }
    std::size_t getGroup() const { return executionContext().getGroup(); }
    void setDirection(eDirection direction) { executionContext().setDirection(direction); }
    eDirection getDirection() const { return executionContext().getDirection(); }
    std::size_t getLastIterationNb() const { return executionContext().getIterationNb(); }

    void setAxiom(const AxialTree& source) {
        [[maybe_unused]] auto lock = backend().acquireExecutionLock();
        this->setAxiomInContext(source, backend().backendContext());
    }

    AxialTree derive() { return derive(this->getAxiom(), this->derivationLength()); }
    AxialTree derive(std::size_t count) { return derive(this->getAxiom(), count); }
    AxialTree derive(const AxialTree& source) { return derive(source, this->derivationLength()); }
    AxialTree derive(const AxialTree& source, std::size_t count) { return derive(source, 0, count); }

    // The source is the tree after start steps. The axiom is step zero.
    AxialTree derive(const AxialTree& source, std::size_t start, std::size_t count) {
        return derive(source, start, count, false);
    }
    AxialTree derive(const AxialTree& source, std::size_t start, std::size_t count, bool previouslyInterpreted) {
        [[maybe_unused]] auto lock = backend().acquireExecutionLock();
        return deriveTree(source, start, count, previouslyInterpreted, Run::Standalone);
    }

    AxialTree partial_derivation(const AxialTree& source, std::size_t offset, std::size_t length) const {
        return this->partialRewrite(backend().backendContext(), source, offset, length);
    }

    AxialTree decompose(const AxialTree& source) const {
        [[maybe_unused]] auto lock = backend().acquireExecutionLock();
        auto& context = backend().backendContext();
        const bool resetStop = backend().resetStopOnDecompose();
        if (resetStop) context.enableEarlyReturn(false);
        ContextMaintainer scope(&context);
        auto result = decomposeWorkingTree(source);
        if (resetStop) context.enableEarlyReturn(false);
        return result;
    }

protected:
    PGL::Turtle productionQueryTurtle() const { return PGL::Turtle(); }

    void beforeDerivationStep(AxialTree&) {}
    void afterDerivationStep(AxialTree&) {}
    void validateRuleGroup(std::size_t) const {}
    bool resetStopOnDecompose() const { return false; }

    render::HookSceneResult dispatchDerivationHook(DerivationHook hook, AxialTree& tree) {
        executionContext().onDerivationHook(hook, tree);
        return {};
    }

    void plotWorkingTree(AxialTree& source, bool reuseScene) {
        render::plotWorkingTree(source, this->lastComputedScene_, reuseScene,
            [&](AxialTree& tree) { return this->sceneForWorkingTree(tree); },
            [&](DerivationHook hook) { executionContext().onDerivationHook(hook, source); });
    }

    AxialTree decomposeWorkingTree(const AxialTree& source) const {
        const auto group = getGroup();
        if (!source.empty() && !this->empty()) backend().validateRuleGroup(group);
        return this->decomposeString(source, group);
    }

private:
    void prepareProductionQueries(AxialTree& source) override {
        const auto& system = backend();
        decltype(auto) turtle = system.productionQueryTurtle();
        system.interpretWorkingTree(source, turtle, false);
    }

    Backend& backend() { return static_cast<Backend&>(*this); }
    const Backend& backend() const { return static_cast<const Backend&>(*this); }

    AxialTree deriveTree(const AxialTree& source, std::size_t start, std::size_t count,
                         bool previouslyInterpreted, Run run) {
        auto& system = backend();
        return this->runDerivation(system.backendContext(), source, start, count, previouslyInterpreted, run,
            [&](DerivationHook hook, AxialTree& tree) { return system.dispatchDerivationHook(hook, tree); },
            [&](AxialTree& tree) { system.beforeDerivationStep(tree); },
            [&](AxialTree& tree) { system.afterDerivationStep(tree); },
            [&](std::size_t group) { system.validateRuleGroup(group); });
    }

    AxialTree deriveFrame(const AxialTree& tree, std::size_t step, bool previouslyInterpreted) {
        return deriveTree(tree, step, 1, previouslyInterpreted, Run::Continuation);
    }
};

} // namespace lpy::core
