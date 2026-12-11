// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"
#include "../core/ruleexecution.h"
#include "../core/render/scene_cache.h"

namespace lpy {
namespace core::syntax { struct SourceDocument; }

namespace cpp {

class Lsystem : public core::RuleExecution<LsysRule> {
    using Base = core::RuleExecution<LsysRule>;

public:
    LPY_CPP_API Lsystem();
    explicit Lsystem(const std::string& filename) : Lsystem() { read(filename); }
    LPY_CPP_API void read(const std::string& filename);
    LPY_CPP_API void setCode(const std::string& code);

    LPY_CPP_API ParamModule makeModule(const std::string& name, const std::vector<ParameterValue>& values) const;

    void addRule(const LsysRule& rule, eRuleType type = eProduction, std::size_t group = 0) {
        registerRule(rule, type, group).setGroupId(group);
    }
    void addProductionRule(const LsysRule& rule, std::size_t group = 0) { addRule(rule, eProduction, group); }
    void addDecompositionRule(const LsysRule& rule, std::size_t group = 0) { addRule(rule, eDecomposition, group); }
    void addInterpretationRule(const LsysRule& rule, std::size_t group = 0) { addRule(rule, eInterpretation, group); }
    void addSubLsystem(const Lsystem& system) { appendRules(system); }

    LsysContext& context() { return context_; }
    const LsysContext& context() const { return context_; }
    core::LsysContext& executionContext() { return context_; }
    const core::LsysContext& executionContext() const { return context_; }
    void setAxiom(const core::AxialTree& axiom) {
        if (context_.axiomDecompositionEnabled()) {
            core::ContextMaintainer<LsysContext> scope(&context_);
            setDecomposedAxiom(axiom, getGroup());
        } else Base::setAxiom(axiom);
    }
    void setGroup(std::size_t group) { context_.useGroup(group); }
    std::size_t getGroup() const { return context_.getGroup(); }
    void setDirection(eDirection direction) { context_.setDirection(direction); }
    eDirection getDirection() const { return context_.getDirection(); }

    void clear() {
        clearDerivation();
        context_.clear();
        moduleFactory_ = {};
        lastComputedScene_.clear();
    }

    core::AxialTree derive() { return derive(getAxiom(), derivationLength()); }
    core::AxialTree derive(std::size_t iterations) { return derive(getAxiom(), iterations); }
    core::AxialTree derive(const core::AxialTree& source) { return derive(source, derivationLength()); }
    LPY_CPP_API core::AxialTree derive(const core::AxialTree& source, std::size_t iterations);
    // The source is the tree after startingIteration steps. The axiom is step zero.
    LPY_CPP_API core::AxialTree derive(const core::AxialTree& source, std::size_t startingIteration,
                                     std::size_t iterations);

    core::AxialTree animate() { return animate(context_.get_animation_timestep()); }
    core::AxialTree animate(double dt) { return animate(dt, derivationLength()); }
    core::AxialTree animate(double dt, std::size_t iterations) { return animate(dt, 0, iterations); }
    core::AxialTree animate(double dt, std::size_t start, std::size_t iterations) {
        return animate(getAxiom(), dt, start, iterations);
    }
    LPY_CPP_API core::AxialTree animate(const core::AxialTree& source, double dt, std::size_t start,
                                       std::size_t iterations);

    void record(const std::string& prefix, const std::string& suffix = "png") {
        record(prefix, derivationLength(), suffix);
    }
    void record(const std::string& prefix, std::size_t iterations, const std::string& suffix = "png") {
        record(prefix, 0, iterations, suffix);
    }
    void record(const std::string& prefix, std::size_t start, std::size_t iterations, const std::string& suffix = "png") {
        record(prefix, getAxiom(), start, iterations, suffix);
    }
    LPY_CPP_API void record(const std::string& prefix, const core::AxialTree& source, std::size_t start,
                            std::size_t iterations, const std::string& suffix = "png");

    core::AxialTree decompose(const core::AxialTree& source) const {
        core::ContextMaintainer<LsysContext> scope(&context_);
        return decomposeString(source, getGroup());
    }
    core::AxialTree partial_derivation(const core::AxialTree& source, std::size_t offset, std::size_t length) const {
        return partialRewrite(context_, source, offset, length);
    }
    core::AxialTree applyInterpretationRules(const core::AxialTree& source) const {
        core::ContextMaintainer<LsysContext> scope(&context_);
        return rewriteRecursively(source, selectInterpretationRules(getGroup()), interpretationMaxDepth());
    }
    LPY_CPP_API void applyTurtleQueries(core::AxialTree& commands) const;
    LPY_CPP_API PGL::ScenePtr renderScene(const core::AxialTree& commands) const;

    core::AxialTree interpret(const core::AxialTree& source) const {
        core::ContextMaintainer<LsysContext> scope(&context_);
        const auto rules = selectInterpretationRules(getGroup());
        if (!context_.hasHook(DerivationHook::StartInterpretation) && !context_.hasHook(DerivationHook::EndInterpretation))
            return rewriteRecursively(source, rules, interpretationMaxDepth());
        auto working = source;
        return interpretString(working, rules,
            [this](DerivationHook hook, core::AxialTree& input) { context_.runHook(hook, input); });
    }
    LPY_CPP_API void plot(const core::AxialTree& source, bool checkLastComputedScene = false) const;
    LPY_CPP_API PGL::ScenePtr sceneInterpretation(const core::AxialTree& source) const;
    PGL::ScenePtr getLastComputedScene() const { return lastComputedScene_.get(); }

    using Base::getDebugger;
    using Base::setDebugger;

private:
    core::AxialTree deriveWithNativeHooks(const core::AxialTree& source, std::size_t start,
                                         std::size_t iterations, DerivationRun run);
    using ModuleFactory = std::function<ParamModule(const std::string&, const std::vector<ParameterValue>&)>;
    ModuleFactory moduleFactory_;
    class SourceBuilder;
    void loadDocument(const core::syntax::SourceDocument& document, const std::string& filename);

    mutable LsysContext context_;
    core::render::SceneCache lastComputedScene_;
};

} // namespace cpp
} // namespace lpy
