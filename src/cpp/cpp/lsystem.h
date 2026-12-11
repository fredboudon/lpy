// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"
#include "../core/systemexecution.h"

namespace lpy {
namespace core::syntax { struct SourceDocument; }

namespace cpp {

class Lsystem : public core::SystemExecution<Lsystem, LsysRule, std::vector<ParameterValue>> {
    friend class core::SystemExecution<Lsystem, LsysRule, std::vector<ParameterValue>>;
    friend class core::render::FrameExecution<Lsystem>;
    friend class core::render::InterpretationExecution<Lsystem>;
    using Base = core::SystemExecution<Lsystem, LsysRule, std::vector<ParameterValue>>;

public:
    LPY_CPP_API Lsystem();
    explicit Lsystem(const std::string& filename) : Lsystem() { read(filename); }

    void addRule(const LsysRule& rule, eRuleType type = eProduction, std::size_t group = 0) {
        registerRule(rule, type, group).setGroupId(group);
    }
    void addProductionRule(const LsysRule& rule, std::size_t group = 0) { addRule(rule, eProduction, group); }
    void addDecompositionRule(const LsysRule& rule, std::size_t group = 0) { addRule(rule, eDecomposition, group); }
    void addInterpretationRule(const LsysRule& rule, std::size_t group = 0) { addRule(rule, eInterpretation, group); }

    void setProductionRuleParallelizable(std::size_t index, std::size_t group = 0, bool enabled = true) {
        auto& rule = backendRule(*rules_.at(group).getGroup(eProduction).at(index));
        rule.setParallelizable(enabled);
        ++ruleRevision_;
    }

    LsysContext& context() { return *Base::context(); }
    const LsysContext& context() const { return *Base::context(); }
    using Base::getDebugger;
    using Base::setDebugger;

private:
    LPY_CPP_API bool supportsParallelSource(const core::AxialTree& source) const override;
    void clearBackendState() { moduleFactory_ = {}; }
    LPY_CPP_API ParamModule makeBackendModule(const std::string& name, const std::vector<ParameterValue>& values) const;
    LsysContext& backendContext() const { return context_; }
    LPY_CPP_API core::render::HookSceneResult dispatchDerivationHook(core::DerivationHook hook, core::AxialTree& tree);
    LPY_CPP_API core::render::TreeInterpreter commandInterpreter(PGL::Turtle& turtle) const;
    LPY_CPP_API void postDraw(const core::AxialTree& source) const;
    PGL::PglTurtle interpretationTurtle() const { return PGL::PglTurtle(); }
    LPY_CPP_API core::AxialTree interpretWorkingTree(core::AxialTree& source, PGL::Turtle& turtle, bool collect) const;
    using ModuleFactory = std::function<ParamModule(const std::string&, const std::vector<ParameterValue>&)>;
    ModuleFactory moduleFactory_;
    class SourceBuilder;
    LPY_CPP_API void reloadModel(std::string source, const std::string& filename);
    void loadDocument(const core::syntax::SourceDocument& document, const std::string& filename, const std::string& label);

    mutable LsysContext context_;
};

} // namespace cpp
} // namespace lpy
