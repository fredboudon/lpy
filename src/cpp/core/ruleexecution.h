// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsystem.h"
#include "debugger.h"
#include "parallelproduction.h"
#include "render/scene_cache.h"
#include <utility>

namespace lpy::core {

// Typed captures, matching and debugger callbacks stay in the execution engine.
template<class Rule>
class RuleExecution : public Lsystem {
    friend class Lsystem;
    static_assert(std::is_base_of_v<LsysRule, Rule>,
                  "RuleExecution: Rule must derive from core::LsysRule");
public:
    using Arguments = typename Rule::Arguments;
    using RuleMap = RulePtrMap<Rule>;
    using Debugger = core::Debugger<Rule>;

    void setProductionThreadCount(std::size_t count) { productionThreadCount_ = std::max<std::size_t>(1, count); }
    std::size_t productionThreadCount() const { return productionThreadCount_; }

    bool hasDebugger() const { return bool(debugger_); }
    void clearDebugger() { debugger_.reset(); }
    PGL::ScenePtr getLastComputedScene() const { return lastComputedScene_.get(); }

    const Rule& productionRule(std::size_t index, std::size_t group) const {
        return backendRule(productionRuleBase(index, group));
    }
    const Rule& decompositionRule(std::size_t index, std::size_t group) const {
        return backendRule(*rules_.at(group).getGroup(eDecomposition).at(index));
    }
    const Rule& interpretationRule(std::size_t index, std::size_t group) const {
        return backendRule(*rules_.at(group).getGroup(eInterpretation).at(index));
    }
    struct ApplyRule {
        bool operator()(const Rule& rule, String& destination, const Arguments& captures,
                        Iterator, Iterator, eDirection direction) const {
            return rule.applyTo(destination, captures, nullptr, direction);
        }

        bool operator()(const LsysRule& rule, const String& source, Iterator position, String& destination,
                        Iterator& next, IteratorMap* map, eDirection direction,
                        const LsysRule::AcceptPosition& accept) const {
            return rule.rewriteProduction(source, position, destination, next, map, direction, accept);
        }
    };

    template<class Apply = ApplyRule, class Identity = IgnoreIdentity>
    static RewriteResult rewriteRange(const String& source, const RuleMap& rules, std::size_t offset,
                                      std::size_t length, eDirection direction, bool skipCuts, int bracketMapping,
                                      Apply apply = {}, Identity identity = {}) {
        const auto rewrite = [&](auto mixed) {
            return rewriteRangeImpl(source, offset, length, direction, skipCuts, bracketMapping,
                [&](String& output, Iterator current, Iterator& next, IteratorMap* map, const auto& accept) {
                    return rewriteAt<decltype(mixed)::value>(source, rules, output, current, next, map,
                                                             direction, accept, apply);
                }, identity);
        };
        return rules.hasForeignRules() ? rewrite(std::true_type{}) : rewrite(std::false_type{});
    }

protected:
    render::SceneCache lastComputedScene_;
    static const Rule& backendRule(const LsysRule& rule) { return dynamic_cast<const Rule&>(rule); }
    static Rule& backendRule(LsysRule& rule) { return dynamic_cast<Rule&>(rule); }
    void setDebugger(std::shared_ptr<Debugger> debugger) { debugger_ = std::move(debugger); }
    std::shared_ptr<Debugger> getDebugger() const { return debugger_; }

    enum class DerivationRun {
        Standalone,
        Continuation
    };

    class ScopedStopReset {
    public:
        explicit ScopedStopReset(LsysContext& context, bool enabled = true) : context_(context), enabled_(enabled) {
            if (enabled_) context_.enableEarlyReturn(false);
        }
        ScopedStopReset(const ScopedStopReset&) = delete;
        ScopedStopReset& operator=(const ScopedStopReset&) = delete;
        ~ScopedStopReset() { if (enabled_) context_.enableEarlyReturn(false); }

    private:
        LsysContext& context_;
        bool enabled_;
    };

    template<class Context, class Dispatch, class Before, class After, class Validate>
    String runDerivation(Context& context, const String& source, std::size_t start, std::size_t count,
                         bool previouslyInterpreted, DerivationRun run, Dispatch dispatch,
                         Before before, After after, Validate validateGroup) {
        const ScopedStopReset stopReset(context, run != DerivationRun::Continuation);
        ContextMaintainer<Context> scope(&context);
        lastComputedScene_.clear();
        context.frameDisplay(true);
        const auto beginStep = [&](String& tree, std::size_t index) {
            lastComputedScene_.clear();
            before(tree);
            context.frameDisplay(index + 1 == count);
        };
        const auto endStep = [&](String& tree, std::size_t index) {
            if (index + 1 < count) after(tree);
            return true;
        };
        const auto getState = [&] {
            const auto group = context.getGroup();
            validateGroup(group);
            return IterationControl{context.getDirection(), group};
        };
        const auto dispatchHook = [&](DerivationHook hook, String& tree, bool) {
            auto result = dispatch(hook, tree);
            if (hook != DerivationHook::EndEach && hook != DerivationHook::End) return;
            if (result.replacement) {
                lastComputedScene_.set(std::move(*result.replacement));
            } else if (result.snapshot && (hook != DerivationHook::End || !lastComputedScene_.get())) {
                lastComputedScene_.set(std::move(*result.snapshot));
            }
        };
        return deriveWithCallbacks(*this, context, source, start, count, previouslyInterpreted,
                                   dispatchHook, beginStep, endStep, getState);
    }

    virtual void prepareProductionQueries(String&) {}
    virtual bool supportsParallelSource(const String&) const { return false; }
    virtual std::size_t requestedProductionThreadCount() const { return productionThreadCount(); }
    virtual bool acceptsForeignProductionRule(const LsysRule&) const { return false; }

    bool acceptsRuleBackend(const LsysRule& rule, eRuleType type) const final {
        return dynamic_cast<const Rule*>(&rule) ||
               (type == eProduction && acceptsForeignProductionRule(rule));
    }

    template<class Visitor>
    void forEachBackendRule(Visitor visit) const {
        for (const auto& group : rules_) {
            for (auto type : {eProduction, eDecomposition, eInterpretation}) {
                for (const auto& owned : group.getGroup(type)) {
                    if (auto* rule = dynamic_cast<Rule*>(owned.get())) visit(*rule);
                }
            }
        }
    }

    Rule& registerRule(const Rule& rule, eRuleType type, std::size_t group) {
        return storeTypedRuleCopy(rule, type, group);
    }

    RuleMap selectRules(eRuleType type, std::size_t group, eDirection direction, bool* hasQuery = nullptr) const {
        const auto selected = selectCandidates(type, group, direction, hasQuery);
        return selected.empty() ? RuleMap{} : RuleMap(selected, direction);
    }

    RuleMap selectInterpretationRules(std::size_t group) const {
        return selectRules(eInterpretation, group, eForward);
    }

    static RewriteResult recursiveStep(const String& source, const RuleMap& rules, std::size_t depth) {
        return recursiveStep(source, rules, depth, [](Arguments&) {});
    }

    template<class PrepareArguments>
    static RewriteResult recursiveStep(const String& source, const RuleMap& rules, std::size_t depth,
                                       PrepareArguments prepare) {
        RewriteResult result;
        struct CollectModules {
            PrepareArguments& prepare;
            void interpret(const core::ParamModule&) const {}
            void parameters(Arguments& arguments) const { prepare(arguments); }
            void incId(std::size_t) const {}
            bool earlyReturn() const { return false; }
        } collect{prepare};
        result.matched = traverseRecursively(source, rules, depth, collect, &result.output, false);
        return result;
    }

    String rewriteRecursively(const String& source, const RuleMap& rules, std::size_t depth) const {
        return rules.empty() ? source : recursiveStep(source, rules, depth).output;
    }

    template<class PrepareArguments>
    String rewriteRecursively(const String& source, const RuleMap& rules, std::size_t depth,
                              PrepareArguments prepare) const {
        return rules.empty() ? source : recursiveStep(source, rules, depth, prepare).output;
    }

    String decomposeString(const String& source, std::size_t group) const {
        return rewriteRecursively(source, selectRules(eDecomposition, group, eForward), decompositionDepth_);
    }

    template<class Context>
    void setAxiomInContext(const String& axiom, Context& context) {
        if (context.axiomDecompositionEnabled()) {
            ContextMaintainer<Context> scope(&context);
            Lsystem::setAxiom(decomposeString(axiom, context.getGroup()));
        } else Lsystem::setAxiom(axiom);
    }

    template<class Source, class Interpreter>
    static bool traverseRecursively(Source& source, const RuleMap& rules, std::size_t depth,
                                    Interpreter& interpreter, String* output, bool withId = true) {
        const auto attempt = [&](const String& input, String& production, Iterator position, Iterator& next,
                                 const auto& accept) {
            const auto apply = [&](const Rule& rule, String& destination, Arguments& arguments,
                                   Iterator, Iterator, eDirection direction) {
                interpreter.parameters(arguments);
                return rule.applyTo(destination, arguments, nullptr, direction);
            };
            return rewriteAt(input, rules, production, position, next, nullptr, eForward, accept, apply);
        };
        return Lsystem::traverseRecursively(source, depth, interpreter, output, attempt, withId);
    }

    template<class Interpreter>
    static String interpretTree(String& source, const RuleMap* rules, Interpreter& interpreter,
                                std::size_t depth, bool collect) {
        String output;
        if (source.empty()) return output;
        auto initial = interpreter.lifecycle(DerivationHook::StartInterpretation, source);
        for (auto& module : initial) interpreter.interpret(module);
        if (collect) output.append(initial);
        interpreter.start();
        if (rules) {
            traverseRecursively(source, *rules, depth, interpreter, collect ? &output : nullptr);
        } else {
            interpreter.commands(source);
            if (collect) output.append(source);
            // Direct interpretation finishes the turtle before EndInterpretation.
            interpreter.stop();
        }
        auto final = interpreter.lifecycle(DerivationHook::EndInterpretation, source);
        if (!rules && collect) output.append(final);
        for (auto& module : final) interpreter.interpret(module);
        if (rules) {
            interpreter.stop();
            if (collect) output.append(final);
        }
        return output;
    }

    enum class RuleAttempt { Applied, Declined, IgnoredError };

    template<class Execute>
    static RewriteResult debugRewrite(const String& source, const RuleMap& rules, eDirection direction,
                                      Debugger& debugger, Execute execute) {
        if (source.empty()) return {source, false};
        const typename Debugger::StepScope active(debugger, source);
        debugger.begin(source, direction);
        const auto apply = [&](const Rule& rule, String& destination, const Arguments& captures,
                               Iterator position, Iterator next, eDirection dir) {
            const auto first = dir == eForward ? position : next == source.end() ? source.begin() : std::next(next);
            const auto last = dir == eForward ? next : std::next(position);
            std::size_t length = 0;
            const auto attempt = execute(rule, destination, captures, first, last, &length, dir);
            if (attempt != RuleAttempt::IgnoredError && debugger.shouldStop(first, last, &rule)) {
                if (attempt == RuleAttempt::Applied)
                    debugger.total_match(first, last, destination, length, &rule, captures);
                else debugger.partial_match(first, last, destination, &rule, captures);
            }
            return attempt == RuleAttempt::Applied;
        };
        const auto identity = [&](Iterator position, const String& destination) {
            if (debugger.shouldStop(position)) debugger.identity(position, destination);
        };
        auto result = rewriteRange(source, rules, 0, source.size(), direction, true, 1, apply, identity);
        debugger.end(result.output);
        return result;
    }

    template<class Context>
    String partialRewrite(Context& context, const String& source, std::size_t offset, std::size_t length) const {
        ContextMaintainer<Context> scope(&context);
        const IterationControl state{context.getDirection(), context.getGroup()};
        const auto production = selectRules(eProduction, state.group, state.direction);
        auto result = rewriteRange(source, production, offset, length, state.direction, false, 1);
        return decomposeString(result.output, state.group);
    }

    // Called with the rule exception active.
    virtual RuleAttempt recoverProductionError(Debugger& debugger, Iterator first, Iterator last,
            String& output, const Rule& rule, const Arguments& captures, eDirection) {
        if (!debugger.error_match(first, last, output, &rule, captures)) throw;
        return RuleAttempt::IgnoredError;
    }

    template<class Context>
    RewriteResult stepProduction(Context& context, String& source, const RuleMap& rules,
                                 bool query, eDirection direction) {
        ContextMaintainer<Context> scope(&context);
        // A callback may detach or replace the debugger during this step.
        const auto debugger = getDebugger();
        if (query && !source.empty()) prepareProductionQueries(source);
        if (debugger) {
            const auto execute = [&](const Rule& rule, String& output, const Arguments& captures,
                                     Iterator first, Iterator last, std::size_t* length, eDirection dir) {
                try {
                    return rule.applyTo(output, captures, length, dir) ? RuleAttempt::Applied : RuleAttempt::Declined;
                } catch (...) {
                    return recoverProductionError(*debugger, first, last, output, rule, captures, dir);
                }
            };
            return debugRewrite(source, rules, direction, *debugger, execute);
        }
        const auto threads = requestedProductionThreadCount();
        if (threads > 1 && source.size() > 1 && rules.supportsParallelProduction() &&
            supportsParallelSource(source) &&
            std::none_of(source.cbegin(), source.cend(), [](const auto& module) { return module.isCut(); })) {
            auto* production = context.productionContext();
            if (!production || !production->hasPendingProduction())
                return rewriteParallel(source, rules, direction, threads, context.brackectMappingOptimLevel(), production);
        }
        return rewriteRange(source, rules, 0, source.size(), direction, true, context.brackectMappingOptimLevel());
    }

    bool inheritanceEnabled() const { return Rule::Matching::isInheritanceModuleMatchingActivated(); }

private:
    struct ParallelApply {
        LsysContextWithProduction* context;

        template<class... Args>
        bool operator()(Args&&... args) const {
            LsysContextWithProduction::ProductionScope scope(context);
            return ApplyRule{}(std::forward<Args>(args)...);
        }
    };

    RewriteResult rewriteParallel(const String& source, const RuleMap& rules, eDirection direction,
                                  std::size_t threads, int bracketMapping,
                                  LsysContextWithProduction* context) const {
        const auto count = std::min(threads, source.size());
        const auto quotient = source.size() / count;
        const auto remainder = source.size() % count;
        std::vector<RewriteResult> parts(count);
        runProductionTasks(count, [&](std::size_t task) {
            const auto index = direction == eForward ? task : count - 1 - task;
            const auto start = index * quotient + std::min(index, remainder);
            const auto length = quotient + (index < remainder ? 1 : 0);
            parts[index] = rewriteRange(source, rules, start, length, direction, true, bracketMapping,
                                        ParallelApply{context});
        });
        RewriteResult result;
        for (const auto& part : parts) {
            result.output.append(part.output);
            result.matched = result.matched || part.matched;
        }
        return result;
    }

    std::shared_ptr<Debugger> debugger_;
    std::size_t productionThreadCount_ = 1;

    // Decomposition and interpretation groups contain only host rules.
    template<bool Mixed = false, class Accept, class Apply>
    static bool rewriteAt(const String& source, const RuleMap& rules, String& destination, Iterator current,
                          Iterator& next, IteratorMap* map, eDirection direction, Accept accept, Apply apply) {
        return rules.template anyCandidate<Mixed>(current->getClassId(), [&](const Rule& rule) {
            auto candidate = current;
            constexpr bool staticProductionOnly = !Mixed && std::is_same_v<Apply, ApplyRule>;
            if (rule.template matchAndApply<staticProductionOnly>(source, current, destination, candidate, map, direction,
                                    [&](Arguments& captures) {
                                        return accept(candidate) &&
                                               apply(rule, destination, captures, current, candidate, direction);
                                    })) {
                next = candidate;
                return true;
            }
            return false;
        }, [&](const LsysRule& rule) {
            auto candidate = current;
            const auto execute = [&] {
                if constexpr (std::is_same_v<Apply, ParallelApply>)
                    return apply(rule, source, current, destination, candidate, map, direction, accept);
                // Typed callbacks such as the debugger can inspect host captures only.
                else return ApplyRule{}(rule, source, current, destination, candidate, map, direction, accept);
            };
            if (!execute()) return false;
            next = candidate;
            return true;
        });
    }
};

} // namespace core
