// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsysrule.h"
#include "consider.h"
#include "rulemap.h"
#include "rulegroup.h"
#include "axialtree_manip.h"
#include "lsyscontext.h"
#include <atomic>
#include <memory>

namespace lpy::core {

template<class Rule, class Filter = ConsiderFilterPtr> class LsystemBuilder;

class ConcurrentExecution : public std::runtime_error {
public:
    ConcurrentExecution() : std::runtime_error("Concurrent Access of the Lsystem") {}
};

class Lsystem : public LsystemRuleTypes {
    template<class, class> friend class LsystemBuilder;

public:
    using String = AxialTree;
    using Iterator = String::const_iterator;
    using IteratorMap = String::IteratorMap;
    using RuleSet = core::RuleGroup::RuleSet;

    virtual ~Lsystem() = default;

    bool isRunning() const { return running_.active.load(); }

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
    void addPolymorphicProductionRule(const LsysRule& rule, std::size_t group = 0) {
        addRule(rule, eProduction, group);
    }

    const LsysRule& productionRuleBase(std::size_t index, std::size_t group) const {
        return rule(eProduction, index, group);
    }
    const LsysRule& rule(eRuleType type, std::size_t index, std::size_t group) const {
        return *rules_.at(group).getGroup(type).at(index);
    }
    void addRulesFrom(const Lsystem& system) {
        validateRuleBackends(system);
        RuleGroup::appendCopies(rules_, system.rules_);
        ++ruleRevision_;
    }

    void addSubLsystem(const Lsystem& system) { addRulesFrom(system); }

    std::size_t nbTotalRules() const {
        std::size_t count = 0;
        for (const auto& group : rules_)
            for (auto type : {eProduction, eDecomposition, eInterpretation})
                count += group.getGroup(type).size();
        return count;
    }

    struct RewriteResult {
        String output;
        bool matched = false;
    };

    const LsysRule& addRule(const LsysRule& rule, eRuleType type = eProduction, std::size_t group = 0) {
        return storeRule(rule.clone(), type, group);
    }

    String derive(LsysContext& context, const String& source, std::size_t iterations, bool inheritance = false) {
        const auto lock = acquireExecutionLock();
        PolymorphicExecution execution(*this, inheritance);
        const ActiveContext active(context);
        const auto dispatch = [&](DerivationHook hook, String& tree, bool) { context.invokeHook({hook, tree, &tree}); };
        return deriveWithCallbacks(execution, context, source, 0, iterations, false, dispatch,
            [](String&, std::size_t) {}, [](String&, std::size_t) { return true; },
            [&] { return IterationControl{context.getDirection(), context.getGroup()}; });
    }


protected:
    class ExecutionLock {
    public:
        explicit ExecutionLock(std::atomic<bool>& active) : active_(active) {
            if (active_.exchange(true)) throw ConcurrentExecution();
        }
        ExecutionLock(const ExecutionLock&) = delete;
        ExecutionLock& operator=(const ExecutionLock&) = delete;
        ~ExecutionLock() { active_.store(false); }

    private:
        std::atomic<bool>& active_;
    };
    ExecutionLock acquireExecutionLock() const { return ExecutionLock(running_.active); }

    struct IgnoreIdentity {
        void operator()(Iterator, const String&) const {}
    };

    template<class Attempt, class Identity>
    static RewriteResult rewriteRangeImpl(const String& source, std::size_t offset,
                                          std::size_t length, eDirection direction, bool skipCuts, int bracketMapping,
                                          Attempt attempt, Identity identity) {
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
        CyclicSourceScope cyclic(source);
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
            if (attempt(result.output, current, next, map, accepts)) {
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

    template<class Source, class Interpreter, class Attempt>
    static bool traverseRecursively(Source& source, std::size_t depth,
                                       Interpreter& interpreter, String* output, const Attempt& attempt, bool withId) {
        bool matched = false;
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
            const Iterator position = current;
            if (attempt(source, production, position, next,
                        [&](Iterator candidate) { return candidate > position && candidate <= end; })) {
                matched = true;
                if (depth > 1) traverseRecursively(production, depth - 1, interpreter, output, attempt, false);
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
        return matched;
    }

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

    using RuleGroup = core::RuleGroup;
    static void setIteration(LsysContext& context, std::size_t index) { context.setIterationNb(index); }

    using RuleGroupList = std::vector<RuleGroup>;

    void swapDerivation(Lsystem& other) noexcept {
        using std::swap;
        axiom_.swap(other.axiom_);
        swap(filename_, other.filename_);
        swap(rules_, other.rules_);
        swap(derivationLength_, other.derivationLength_);
        swap(decompositionDepth_, other.decompositionDepth_);
        swap(interpretationDepth_, other.interpretationDepth_);
        swap(ruleRevision_, other.ruleRevision_);
    }

    struct IterationControl {
        eDirection direction;
        std::size_t group;
    };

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

    LsysRule& storeRule(std::unique_ptr<LsysRule> rule, eRuleType type, std::size_t group) {
        if (!rule) throw std::invalid_argument("Cannot register a null rule");
        validateRuleBackend(*rule, type);
        rule->setGroupId(group);
        auto* stored = rule.get();
        ensureGroup(group).add(type, std::move(rule));
        ++ruleRevision_;
        return *stored;
    }

    template<class Rule>
    Rule& storeTypedRuleCopy(const Rule& rule, eRuleType type, std::size_t group) {
        auto owned = rule.clone();
        auto* typed = dynamic_cast<Rule*>(owned.get());
        if (!typed) throw std::invalid_argument("Rule clone must preserve its backend type");
        storeRule(std::move(owned), type, group);
        return *typed;
    }

    void validateRuleBackends(const Lsystem& source) const {
        for (const auto& group : source.rules_)
            for (auto type : {eProduction, eDecomposition, eInterpretation})
                for (const auto& rule : group.getGroup(type))
                    validateRuleBackend(*rule, type);
    }

    virtual bool acceptsRuleBackend(const LsysRule&, eRuleType) const { return true; }

    void validateRuleBackend(const LsysRule& rule, eRuleType type) const {
        if (acceptsRuleBackend(rule, type)) return;
        const char* section = type == eProduction ? "production"
                            : type == eDecomposition ? "decomposition" : "interpretation";
        throw std::invalid_argument(std::string("Incompatible backend for ") + section + " rule");
    }

    RuleIndex::Candidates selectCandidates(eRuleType type, std::size_t group, eDirection direction, bool* hasQuery = nullptr) const {
        if (hasQuery) *hasQuery = false;
        if (rules_.empty()) return {};
        if (group >= rules_.size()) group = 0;
        RuleIndex::Candidates selected;
        const auto select = [&](const RuleSet& candidates) {
            for (const auto& rule : candidates) {
                if (!rule->isCompatible(direction)) continue;
                selected.push_back(rule.get());
                if (hasQuery && rule->hasQuery()) *hasQuery = true;
            }
        };
        select(rules_[group].getGroup(type));
        if (group != 0) select(rules_.front().getGroup(type));
        return selected;
    }

    template<class Execution, class Context, class Dispatch, class Before, class After, class State>
    String deriveWithCallbacks(Execution& execution, Context& context, const String& input, std::size_t start, std::size_t count,
                               bool previouslyInterpreted, Dispatch dispatch, Before before, After after, State getState) {
        String source = input;
        if (start == 0) {
            setIteration(context, 1);
            dispatch(DerivationHook::Start, source, true);
        }
        if (context.isEarlyReturnEnabled()) return source;
        if ((empty() || source.empty()) && context.return_if_no_matching) {
            if (start + count == derivationLength_) {
                setIteration(context, derivationLength_);
                dispatch(DerivationHook::End, source, true);
            }
            return source;
        }
        if (!source.empty() && count > 0) {
            const auto completed = deriveSteps(execution, context, source, count, context.return_if_no_matching,
                                               previouslyInterpreted, start, dispatch, before, after, getState);
            if (start + completed == derivationLength_) dispatch(DerivationHook::End, source, true);
        }
        return source;
    }

    template<class Execution, class Context, class Dispatch, class Before, class After, class State>
    std::size_t deriveSteps(Execution& execution, Context& context, String& source, std::size_t count, bool stopOnNoMatch, bool previouslyInterpreted,
                            std::size_t start, Dispatch dispatch, Before before, After after, State getState) {
        bool matched = true;
        bool productionQueries = false;
        typename Execution::RuleMap production;
        typename Execution::RuleMap decomposition;
        IterationControl previous{eForward, 0};
        std::size_t revision = 0;
        bool inheritance = false;
        std::size_t index = 0;
        for (; (matched || !stopOnNoMatch) && index < count; ++index) {
            before(source, index);
            setIteration(context, start + index + 1);
            const bool displayFrame = index + 1 == count;
            dispatch(DerivationHook::StartEach, source, displayFrame);
            const auto state = getState();
            const bool inherit = execution.inheritanceEnabled();
            if (index == 0 || state.direction != previous.direction || state.group != previous.group ||
                revision != ruleRevision_ || inherit != inheritance) {
                production = execution.selectRules(eProduction, state.group, state.direction, &productionQueries);
                // Decomposition traverses each production forward.
                decomposition = execution.selectRules(eDecomposition, state.group, eForward);
                previous = state;
                revision = ruleRevision_;
                inheritance = inherit;
            }
            matched = false;
            if (!production.empty()) {
                auto result = execution.stepProduction(context, source, production, productionQueries && !previouslyInterpreted,
                                             state.direction);
                source = std::move(result.output);
                matched = result.matched;
                previouslyInterpreted = false;
            }
            if (!decomposition.empty()) {
                auto decomposed = execution.recursiveStep(source, decomposition, decompositionDepth_);
                source = std::move(decomposed.output);
                matched = matched || decomposed.matched;
                previouslyInterpreted = false;
            }
            dispatch(DerivationHook::EndEach, source, displayFrame);
            if (context.isEarlyReturnEnabled() || !after(source, index)) return index + 1;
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
    struct RunningState {
        RunningState() = default;
        RunningState(const RunningState&) {}
        RunningState& operator=(const RunningState&) { return *this; }
        std::atomic<bool> active{false};
    };
    mutable RunningState running_;

    class ActiveContext {
    public:
        explicit ActiveContext(LsysContext& context) : context_(context), entered_(!context.isCurrent()) {
            if (entered_) context_.enterContext();
        }
        ~ActiveContext() { if (entered_) context_.leaveContext(); }
        ActiveContext(const ActiveContext&) = delete;
        ActiveContext& operator=(const ActiveContext&) = delete;
    private:
        LsysContext& context_;
        bool entered_;
    };

    class PolymorphicExecution {
    public:
        struct RuleMap {
            RuleIndex index;
            bool absent = true;
            bool empty() const { return absent; }
        };

        PolymorphicExecution(const Lsystem& system, bool inheritance)
            : system_(system), inheritance_(inheritance) {}

        bool inheritanceEnabled() const { return inheritance_; }
        RuleMap selectRules(eRuleType type, std::size_t group, eDirection direction, bool* query = nullptr) const {
            const auto selected = system_.selectCandidates(type, group, direction, query);
            return {RuleIndex(selected, direction, inheritance_), selected.empty()};
        }

        static RewriteResult stepProduction(LsysContext& context, String& source, const RuleMap& rules,
                                            bool, eDirection direction) {
            return rewriteRangeImpl(source, 0, source.size(), direction, true, context.brackectMappingOptimLevel(),
                [&](String& output, Iterator current, Iterator& next, IteratorMap* map, const auto& accept) {
                    return rewriteAt(source, rules, output, current, next, map, direction, accept);
                }, IgnoreIdentity{});
        }

        static RewriteResult recursiveStep(const String& source, const RuleMap& rules, std::size_t depth) {
            struct Collect {
                void interpret(const ParamModule&) const {}
                void incId(std::size_t) const {}
                bool earlyReturn() const { return false; }
            } collect;
            RewriteResult result;
            result.matched = traverseRecursively(source, depth, collect, &result.output,
                [&](const String& input, String& output, Iterator current, Iterator& next, const auto& accept) {
                    return rewriteAt(input, rules, output, current, next, nullptr, eForward, accept);
                }, false);
            return result;
        }

    private:
        template<class Accept>
        static bool rewriteAt(const String& source, const RuleMap& rules, String& output, Iterator current,
                              Iterator& next, IteratorMap* map, eDirection direction, const Accept& accept) {
            for (const auto* rule : rules.index[current->getClassId()]) {
                auto candidate = current;
                if (rule->rewriteProduction(source, current, output, candidate, map, direction, accept)) {
                    next = candidate;
                    return true;
                }
            }
            return false;
        }

        const Lsystem& system_;
        bool inheritance_;
    };

    std::string filename_;
};

} // namespace core
