// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"
#include "../core/systemexecution.h"

namespace lpy {
namespace core::syntax { struct SourceDocument; }

namespace cpp {

class Lsystem : public core::SystemExecution<Lsystem, LsysRule> {
    friend class core::SystemExecution<Lsystem, LsysRule>;
    friend class core::render::FrameExecution<Lsystem>;
    friend class core::render::InterpretationExecution<Lsystem>;
    using Base = core::SystemExecution<Lsystem, LsysRule>;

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

    LsysContext& context() { return context_; }
    const LsysContext& context() const { return context_; }
    void clear() {
        clearDerivation();
        context_.clear();
        moduleFactory_ = {};
        lastComputedScene_.clear();
    }

    core::AxialTree applyInterpretationRules(const core::AxialTree& source) const {
        core::ContextMaintainer<LsysContext> scope(&context_);
        return rewriteRecursively(source, selectInterpretationRules(getGroup()), interpretationMaxDepth());
    }
    LPY_CPP_API void applyTurtleQueries(core::AxialTree& commands) const;
    LPY_CPP_API PGL::ScenePtr renderScene(const core::AxialTree& commands) const;

    LPY_CPP_API void plot(const core::AxialTree& source, bool checkLastComputedScene = false) const;

    using Base::getDebugger;
    using Base::setDebugger;

private:
    LsysContext& backendContext() const { return context_; }
    LPY_CPP_API core::render::HookSceneResult dispatchDerivationHook(core::DerivationHook hook, core::AxialTree& tree);
    LPY_CPP_API void plotWorkingTree(core::AxialTree& source, bool reuseScene) const;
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
