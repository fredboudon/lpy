// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"
#include "../core/ruleexecution.h"
#include "../core/render/animation.h"
#include "../core/render/interpretation.h"

namespace lpy {
namespace core::syntax { struct SourceDocument; }

namespace cpp {

class Lsystem : public core::RuleExecution<LsysRule>,
                public core::render::FrameExecution<Lsystem>,
                public core::render::InterpretationExecution<Lsystem> {
    friend class core::render::FrameExecution<Lsystem>;
    friend class core::render::InterpretationExecution<Lsystem>;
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
    void addSubLsystem(const Lsystem& system) { addRulesFrom(system); }

    LsysContext& context() { return context_; }
    const LsysContext& context() const { return context_; }
    core::LsysContext& executionContext() { return context_; }
    const core::LsysContext& executionContext() const { return context_; }
    void setAxiom(const core::AxialTree& axiom) { setAxiomInContext(axiom, context_); }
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

    LPY_CPP_API void plot(const core::AxialTree& source, bool checkLastComputedScene = false) const;
    PGL::ScenePtr getLastComputedScene() const { return lastComputedScene_.get(); }

    using Base::getDebugger;
    using Base::setDebugger;

private:
    LsysContext& frameContext() { return context_; }
    LPY_CPP_API core::AxialTree deriveFrame(const core::AxialTree& tree, std::size_t step, bool previouslyInterpreted);
    LPY_CPP_API void plotWorkingTree(core::AxialTree& source, bool reuseScene) const;
    core::AxialTree deriveWithNativeHooks(const core::AxialTree& source, std::size_t start,
                                         std::size_t iterations, DerivationRun run, bool previouslyInterpreted = false);
    PGL::PglTurtle interpretationTurtle() const { return PGL::PglTurtle(); }
    LPY_CPP_API core::AxialTree interpretWorkingTree(core::AxialTree& source, PGL::Turtle& turtle, bool collect) const;
    using ModuleFactory = std::function<ParamModule(const std::string&, const std::vector<ParameterValue>&)>;
    ModuleFactory moduleFactory_;
    class SourceBuilder;
    void loadDocument(const core::syntax::SourceDocument& document, const std::string& filename);

    mutable LsysContext context_;
};

} // namespace cpp
} // namespace lpy
