// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"
#include "../core/lsystem.h"
#include <plantgl/scenegraph/scene/scene.h>

namespace lpy {
namespace core::syntax { struct SourceDocument; }

namespace cpp {

class Lsystem : public core::Lsystem<LsysRule> {
    using Base = core::Lsystem<LsysRule>;

public:
    LPY_API Lsystem();
    explicit Lsystem(const std::string& filename) : Lsystem() { read(filename); }
    LPY_API void read(const std::string& filename);
    LPY_API void setCode(const std::string& code);

    LPY_API ParamModule makeModule(const std::string& name, const std::vector<ParameterValue>& values) const;

    void addRule(LsysRule rule, eRuleType type = eProduction, std::size_t group = 0) {
        rule.setGroupId(group);
        registerRule(std::move(rule), type, group);
    }
    void addProductionRule(LsysRule rule, std::size_t group = 0) { addRule(std::move(rule), eProduction, group); }
    void addDecompositionRule(LsysRule rule, std::size_t group = 0) { addRule(std::move(rule), eDecomposition, group); }
    void addInterpretationRule(LsysRule rule, std::size_t group = 0) { addRule(std::move(rule), eInterpretation, group); }
    void addSubLsystem(const Lsystem& system) { appendRules(system); }

    LsysContext& context() { return context_; }
    const LsysContext& context() const { return context_; }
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
    }

    core::AxialTree derive() { return derive(getAxiom(), derivationLength()); }
    core::AxialTree derive(std::size_t iterations) { return derive(getAxiom(), iterations); }
    core::AxialTree derive(const core::AxialTree& source, std::size_t iterations) {
        core::AxialTree result = source;
        if (result.empty() || empty()) return result;
        core::ContextMaintainer<LsysContext> scope(&context_);
        context_.enableEarlyReturn(false);
        deriveSteps(result, iterations, context_.return_if_no_matching, false,
                    [this](core::AxialTree&, std::size_t index) {
                        context_.setIterationNb(index + 1);
                        return IterationControl{getDirection(), getGroup()};
                    },
                    [this](core::AxialTree&, std::size_t) { return !context_.isEarlyReturnEnabled(); });
        context_.enableEarlyReturn(false);
        return result;
    }

    core::AxialTree decompose(const core::AxialTree& source) const {
        core::ContextMaintainer<LsysContext> scope(&context_);
        return decomposeString(source, getGroup());
    }
    core::AxialTree partial_derivation(const core::AxialTree& source, std::size_t offset, std::size_t length) const {
        core::ContextMaintainer<LsysContext> scope(&context_);
        return partialRewrite(source, offset, length, {getDirection(), getGroup()});
    }
    core::AxialTree interpret(const core::AxialTree& source) const {
        core::ContextMaintainer<LsysContext> scope(&context_);
        const auto rules = selectRules(eInterpretation, getGroup(), eForward);
        if (rules.empty()) return source;
        core::AxialTree working = source;
        core::AxialTree output;
        struct Interpreter {
            void interpret(core::ParamModule&) const {}
            void parameters(MatchArguments&) const {}
            void incId(std::size_t) const {}
            bool earlyReturn() const { return false; }
        } interpreter;
        traverseInterpretation(working, rules, interpretationMaxDepth(), interpreter, &output, false);
        return output;
    }
    bool hasActiveInterpretationRules() const {
        return !selectRules(eInterpretation, getGroup(), eForward).empty();
    }
    LPY_API void plot(const core::AxialTree& source) const;
    LPY_API PGL::ScenePtr sceneInterpretation(const core::AxialTree& source) const;

    void setDebugger(std::shared_ptr<Debugger> debugger) { debugger_ = std::move(debugger); }
    std::shared_ptr<Debugger> getDebugger() const { return debugger_; }
    bool hasDebugger() const { return bool(debugger_); }
    void clearDebugger() { debugger_.reset(); }

private:
    using ModuleFactory = std::function<ParamModule(const std::string&, const std::vector<ParameterValue>&)>;
    ModuleFactory moduleFactory_;
    class SourceBuilder;
    void loadDocument(const core::syntax::SourceDocument& document, const std::string& filename);

    core::AxialTree stepProduction(core::AxialTree& source, const RuleMap& rules, bool, bool& matched,
                                eDirection direction) override {
        if (auto debugger = debugger_) {
            const auto execute = [&](const LsysRule& rule, core::AxialTree& output, const Arguments& captures,
                                     Iterator first, Iterator last, std::size_t* length, eDirection dir) {
                try {
                    return rule.applyTo(output, captures, length, dir) ? RuleAttempt::Applied : RuleAttempt::Declined;
                } catch (...) {
                    if (!debugger->error_match(first, last, output, &rule, captures)) throw;
                    return RuleAttempt::IgnoredError;
                }
            };
            auto result = debugRewrite(source, rules, direction, *debugger, execute);
            matched = result.matched;
            return std::move(result.output);
        }
        auto result = rewriteRange(source, rules, 0, source.size(), direction, true, context_.brackectMappingOptimLevel());
        matched = result.matched;
        return std::move(result.output);
    }

    mutable LsysContext context_;
    std::shared_ptr<Debugger> debugger_;
};

} // namespace cpp
} // namespace lpy
