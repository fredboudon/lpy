// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"
#include "../core/systemexecution.h"
#include "../core/runtimeparameters.h"

namespace lpy {

namespace cpp {

namespace detail { class CompiledModel; }

class Lsystem : public core::SystemExecution<Lsystem, LsysRule, std::vector<ParameterValue>> {
    friend class core::SystemExecution<Lsystem, LsysRule, std::vector<ParameterValue>>;
    friend class core::render::FrameExecution<Lsystem>;
    friend class core::render::InterpretationExecution<Lsystem>;
    using Base = core::SystemExecution<Lsystem, LsysRule, std::vector<ParameterValue>>;

public:
    static constexpr std::string_view modelLanguage = "cpp";
    static constexpr const char* modelExtensions[] = {".lcpp"};
    static LPY_CPP_API std::unique_ptr<Lsystem> loadModelSource(std::string source, const std::string& filename);

    LPY_CPP_API Lsystem();
    explicit Lsystem(const std::string& filename) : Lsystem() { read(filename); }

    using Base::addRule;
    void addRule(const LsysRule& rule, eRuleType type = eProduction, std::size_t group = 0) {
        registerRule(rule, type, group);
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

    // Owning snapshots and transactional scalar updates at execution boundaries.
    LPY_CPP_API std::vector<core::RuntimeParameterInfo> runtimeParameters() const;
    LPY_CPP_API core::RuntimeParameterValues runtimeParameterValues() const;
    LPY_CPP_API core::RuntimeParameterValue runtimeParameter(const std::string& name) const;
    LPY_CPP_API void setRuntimeParameter(const std::string& name, const core::RuntimeParameterValue& value);
    LPY_CPP_API void setRuntimeParameters(const core::RuntimeParameterValues& values);

private:
    LPY_CPP_API bool supportsParallelSource(const core::AxialTree& source) const override;
    void clearBackendState() {
        moduleFactory_ = {};
        runtimeParameterModel_.reset();
        runtimeParameterLease_ = {};
    }
    LPY_CPP_API ParamModule makeBackendModule(const std::string& name, const std::vector<ParameterValue>& values) const;
    LsysContext& backendContext() const { return context_; }
    const core::render::TurtleAdapter& turtleFallbackAdapter() const { return nativeTurtleAdapter; }
    using ModuleFactory = std::function<ParamModule(const std::string&, const std::vector<ParameterValue>&)>;
    ModuleFactory moduleFactory_;
    std::shared_ptr<detail::CompiledModel> runtimeParameterModel_;
    detail::RuntimeParameterLease runtimeParameterLease_;
    friend class Compilation;
    class SourceBuilder;
    LPY_CPP_API void reloadModel(std::string source, const std::string& filename);

    mutable LsysContext context_;
};

} // namespace cpp
} // namespace lpy
