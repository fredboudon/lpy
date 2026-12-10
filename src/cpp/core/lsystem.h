// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"
#include "rulemap.h"
#include "axialtree_manip.h"
#include "debugger.h"
#include "lsyscontext.h"
#include <memory>

namespace lpy::core {

struct LsystemRuleTypes {
    enum eRuleType { eProduction, eDecomposition, eInterpretation };
};

template<class Rule, class Filter> class LsystemBuilder;

template<class Rule>
class Lsystem : public LsystemRuleTypes {
    template<class, class> friend class LsystemBuilder;

public:
    using String = typename Rule::String;
    using Iterator = typename Rule::Iterator;
    using IteratorMap = typename Rule::IteratorMap;
    using Arguments = typename Rule::Arguments;
    using RuleSet = std::vector<Rule>;
    using RuleMap = RulePtrMap<Rule>;
    using Debugger = core::Debugger<Rule>;

    virtual ~Lsystem() = 0;

    bool hasDebugger() const { return bool(debugger_); }
    void clearDebugger() { debugger_.reset(); }

    const String& getAxiom() const { return axiom_; }
    void setAxiom(const String& axiom) { axiom_ = axiom; }
    virtual void setFilename(const std::string& path) { filename_ = path; }
    virtual std::string getFilename() const { return filename_; }
    std::string getShortFilename() const { return shortFilename(getFilename()); }
    std::size_t derivationLength() const { return derivationLength_; }
    void setDerivationLength(std::size_t length) { derivationLength_ = length; }
    std::size_t decompositionMaxDepth() const { return decompositionDepth_; }
    void setDecompositionMaxDepth(std::size_t depth) { decompositionDepth_ = depth; }
    std::size_t interpretationMaxDepth() const { return interpretationDepth_; }
    void setInterpretationMaxDepth(std::size_t depth) { interpretationDepth_ = depth; }

    bool empty() const { return rules_.empty(); }
    std::size_t nbGroups() const { return rules_.size(); }
    std::size_t nbRules(eRuleType type, std::size_t group) const {
        return group < rules_.size() ? rules_[group].getGroup(type).size() : 0;
    }
    std::size_t nbProductionRules(std::size_t group) const { return nbRules(eProduction, group); }
    std::size_t nbDecompositionRules(std::size_t group) const { return nbRules(eDecomposition, group); }
    std::size_t nbInterpretationRules(std::size_t group) const { return nbRules(eInterpretation, group); }
    const Rule& productionRule(std::size_t index, std::size_t group) const {
        return rules_.at(group).production.at(index);
    }
    const Rule& decompositionRule(std::size_t index, std::size_t group) const {
        return rules_.at(group).decomposition.at(index);
    }
    const Rule& interpretationRule(std::size_t index, std::size_t group) const {
        return rules_.at(group).interpretation.at(index);
    }
    std::size_t nbTotalRules() const {
        std::size_t count = 0;
        for (const auto& group : rules_)
            count += group.production.size() + group.decomposition.size() + group.interpretation.size();
        return count;
    }

    struct RewriteResult {
        String output;
        bool matched = false;
    };

    struct ApplyRule {
        bool operator()(const Rule& rule, String& destination, const Arguments& captures,
                        Iterator, Iterator, eDirection direction) const {
            return rule.applyTo(destination, captures, nullptr, direction);
        }
    };

    struct IgnoreIdentity {
        void operator()(Iterator, const String&) const {}
    };

    template<class Apply = ApplyRule, class Identity = IgnoreIdentity>
    static RewriteResult rewriteRange(const String& source, const RuleMap& rules, std::size_t offset,
                                      std::size_t length, eDirection direction, bool skipCuts, int bracketMapping,
                                      Apply apply = {}, Identity identity = {}) {
        RewriteResult result;
        const auto start = std::min(offset, source.size());
        const auto count = std::min(length, source.size() - start);
        if (count == 0) return result;
        const auto begin = source.begin();
        const auto end = source.end();
        const auto first = begin + start;
        const auto last = first + count;
        const bool forward = direction == eForward;
        const auto limit = forward ? last : first == begin ? end : std::prev(first);
        IteratorMap mappings;
        auto* map = bracketMapping > 0 ? &mappings : nullptr;
        if (bracketMapping == 2) endBracket(begin, end, map);

        for (auto current = forward ? first : std::prev(last); current != limit;) {
            if (forward && skipCuts && current->isCut()) {
                current = std::min(endBracket(current, end, false), last);
                continue;
            }
            auto next = current;
            const auto accepts = [&](Iterator candidate) {
                if (forward) return candidate > current && candidate <= last;
                return candidate == limit || (candidate >= first && candidate < current);
            };
            if (rewriteAt(source, rules, result.output, current, next, map, direction, accepts, apply)) {
                current = next;
                result.matched = true;
            } else {
                result.output.appendInDirection(*current, direction);
                identity(current, result.output);
                current = forward ? std::next(current) : current == first ? limit : std::prev(current);
            }
        }
        return result;
    }

protected:
    Lsystem() = default;

    static std::string shortFilename(const std::string& path) {
#ifdef _WIN32
        const auto separator = path.find_last_of("/\\");
#else
        const auto separator = path.find_last_of('/');
#endif
        return separator == std::string::npos ? path : path.substr(separator + 1);
    }

    static std::string sourceModuleName(const std::string& path) {
        const auto name = shortFilename(path);
        return name.substr(0, name.find('.'));
    }

    struct RuleGroup {
        const RuleSet& getGroup(eRuleType type) const {
            switch (type) {
                case eDecomposition: return decomposition;
                case eInterpretation: return interpretation;
                default: return production;
            }
        }
        RuleSet& getGroup(eRuleType type) {
            switch (type) {
                case eDecomposition: return decomposition;
                case eInterpretation: return interpretation;
                default: return production;
            }
        }

        RuleSet production;
        RuleSet decomposition;
        RuleSet interpretation;
    };
    using RuleGroupList = std::vector<RuleGroup>;

    struct IterationControl {
        eDirection direction;
        std::size_t group;
    };

    void setDebugger(std::shared_ptr<Debugger> debugger) { debugger_ = std::move(debugger); }
    std::shared_ptr<Debugger> getDebugger() const { return debugger_; }

    virtual void prepareProductionQueries(String&) {}
    virtual bool parallelProductionEnabled() const { return false; }
    virtual RewriteResult parallelProduction(String&, const RuleMap&, eDirection) {
        throw std::logic_error("Parallel production is unavailable");
    }

    void clearDerivation() {
        axiom_.clear();
        filename_.clear();
        rules_.clear();
        derivationLength_ = decompositionDepth_ = interpretationDepth_ = 1;
        ++ruleRevision_;
    }

    RuleGroup& ensureGroup(std::size_t group) {
        if (group >= rules_.size()) rules_.resize(group + 1);
        return rules_[group];
    }

    void appendRules(const Lsystem& system) {
        const auto append = [&](const RuleGroupList& groups) {
            for (std::size_t index = 0; index < groups.size(); ++index) {
                auto& target = ensureGroup(index);
                for (auto type : {eProduction, eDecomposition, eInterpretation}) {
                    auto& rules = target.getGroup(type);
                    const auto& imported = groups[index].getGroup(type);
                    rules.insert(rules.end(), imported.begin(), imported.end());
                }
            }
        };
        if (&system == this) {
            const auto snapshot = rules_;
            append(snapshot);
        } else append(system.rules_);
        ++ruleRevision_;
    }

    template<class Value>
    Rule& registerRule(Value&& rule, eRuleType type, std::size_t group) {
        auto& candidates = ensureGroup(group).getGroup(type);
        candidates.push_back(std::forward<Value>(rule));
        ++ruleRevision_;
        return candidates.back();
    }

    RuleMap selectRules(eRuleType type, std::size_t group, eDirection direction, bool* hasQuery = nullptr) const {
        if (hasQuery) *hasQuery = false;
        if (rules_.empty()) return {};
        if (group >= rules_.size()) group = 0;
        typename RuleMap::RulePtrSet selected;
        const auto select = [&](const RuleSet& candidates) {
            for (const auto& rule : candidates) {
                if (!rule.isCompatible(direction)) continue;
                selected.push_back(&rule);
                if (hasQuery && rule.hasQuery()) *hasQuery = true;
            }
        };
        select(rules_[group].getGroup(type));
        if (group != 0) select(rules_.front().getGroup(type));
        if (selected.empty()) return {};
        return RuleMap(selected, direction);
    }

    RuleMap selectInterpretationRules(std::size_t group) const {
        return selectRules(eInterpretation, group, eForward);
    }

    static RewriteResult recursiveStep(const String& source, const RuleMap& rules, std::size_t depth) {
        RewriteResult result;
        const auto end = source.end();
        for (auto current = source.begin(); current != end;) {
            if (current->isCut()) {
                current = endBracket(current, end, false);
                continue;
            }
            String production;
            auto next = current;
            if (rewriteAt(source, rules, production, current, next, nullptr, eForward,
                          [&](Iterator candidate) { return candidate > current && candidate <= end; }, ApplyRule{})) {
                if (depth > 1) production = recursiveStep(production, rules, depth - 1).output;
                result.output.append(production);
                current = next;
                result.matched = true;
            } else {
                result.output.append(*current);
                ++current;
            }
        }
        return result;
    }

    String decomposeString(const String& source, std::size_t group) const {
        const auto rules = selectRules(eDecomposition, group, eForward);
        return rules.empty() ? source : recursiveStep(source, rules, decompositionDepth_).output;
    }

    void setDecomposedAxiom(const String& axiom, std::size_t group) {
        axiom_ = decomposeString(axiom, group);
    }

    template<class Interpreter>
    static void traverseInterpretation(String& source, const RuleMap& rules, std::size_t depth,
                                       Interpreter& interpreter, String* output, bool withId = true) {
        auto current = source.begin();
        const auto end = static_cast<const String&>(source).end();
        for (; current != end && !interpreter.earlyReturn();) {
            if (current->isCut()) {
                const auto skipped = std::distance(Iterator(current), endBracket(Iterator(current), end, false));
                current += skipped;
                if (withId) interpreter.incId(skipped);
                continue;
            }
            String production;
            Iterator next = current;
            const auto apply = [&](const Rule& rule, String& destination, Arguments& arguments,
                                   Iterator, Iterator, eDirection direction) {
                interpreter.parameters(arguments);
                return rule.applyTo(destination, arguments, nullptr, direction);
            };
            const Iterator position = current;
            if (rewriteAt(source, rules, production, position, next, nullptr, eForward,
                          [&](Iterator candidate) { return candidate > position && candidate <= end; }, apply)) {
                if (depth > 1) traverseInterpretation(production, rules, depth - 1, interpreter, output, false);
                else {
                    for (auto& module : production) interpreter.interpret(module);
                    if (output) output->append(production);
                }
                const auto consumed = std::distance(position, next);
                current += consumed;
                if (withId) interpreter.incId(consumed);
            } else {
                interpreter.interpret(*current);
                if (withId) interpreter.incId(1);
                if (output) output->append(*current);
                ++current;
            }
        }
    }

    template<class Interpreter>
    static String interpretTree(String& source, const RuleMap* rules, Interpreter& interpreter,
                                std::size_t depth, bool collect) {
        String output;
        if (source.empty()) return output;
        auto initial = interpreter.init(source);
        for (auto& module : initial) interpreter.interpret(module);
        if (collect) output.append(initial);
        interpreter.start();
        if (rules) {
            traverseInterpretation(source, *rules, depth, interpreter, collect ? &output : nullptr);
        } else {
            interpreter.commands(source);
            if (collect) output.append(source);
            // Direct interpretation finishes the turtle before EndInterpretation.
            interpreter.stop();
        }
        auto final = interpreter.finalize(source);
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

    String partialRewrite(const String& source, std::size_t offset, std::size_t length,
                          IterationControl state) const {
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
        const bool parallel = !debugger && parallelProductionEnabled();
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
        if (parallel) return parallelProduction(source, rules, direction);
        return rewriteRange(source, rules, 0, source.size(), direction, true, context.brackectMappingOptimLevel());
    }

    template<class Context, class Before, class After>
    std::size_t deriveSteps(Context& context, String& source, std::size_t count, bool stopOnNoMatch, bool previouslyInterpreted,
                            Before before, After after) {
        bool matched = true;
        bool productionQueries = false;
        RuleMap production;
        RuleMap decomposition;
        IterationControl previous{eForward, 0};
        std::size_t revision = 0;
        using Matching = typename Rule::Matching;
        bool inheritance = false;
        std::size_t index = 0;
        for (; (matched || !stopOnNoMatch) && index < count; ++index) {
            const auto state = before(source, index);
            const bool inherit = Matching::isInheritanceModuleMatchingActivated();
            if (index == 0 || state.direction != previous.direction || state.group != previous.group ||
                revision != ruleRevision_ || inherit != inheritance) {
                production = selectRules(eProduction, state.group, state.direction, &productionQueries);
                // Decomposition traverses each production forward.
                decomposition = selectRules(eDecomposition, state.group, eForward);
                previous = state;
                revision = ruleRevision_;
                inheritance = inherit;
            }
            if (!production.empty()) {
                auto result = stepProduction(context, source, production, productionQueries && !previouslyInterpreted,
                                             state.direction);
                source = std::move(result.output);
                matched = result.matched;
                previouslyInterpreted = false;
            }
            if (!decomposition.empty()) {
                auto decomposed = recursiveStep(source, decomposition, decompositionDepth_);
                source = std::move(decomposed.output);
                matched = matched || decomposed.matched;
                previouslyInterpreted = false;
            }
            if (!after(source, index)) break;
        }
        return index;
    }

    String axiom_;
    RuleGroupList rules_;
    std::size_t derivationLength_ = 1;
    std::size_t decompositionDepth_ = 1;
    std::size_t interpretationDepth_ = 1;
    std::size_t ruleRevision_ = 0;

private:
    std::shared_ptr<Debugger> debugger_;
    std::string filename_;

    template<class Accept, class Apply>
    static bool rewriteAt(const String& source, const RuleMap& rules, String& destination, Iterator current,
                          Iterator& next, IteratorMap* map, eDirection direction, Accept accept, Apply apply) {
        return rules.anyCandidate(current->getClassId(), [&](const Rule& rule) {
            auto candidate = current;
            if (rule.matchAndApply(source, current, destination, candidate, map, direction,
                                    [&](Arguments& captures) {
                                        return accept(candidate) &&
                                               apply(rule, destination, captures, current, candidate, direction);
                                    })) {
                next = candidate;
                return true;
            }
            return false;
        });
    }
};

template<class Rule>
Lsystem<Rule>::~Lsystem() = default;

} // namespace core
