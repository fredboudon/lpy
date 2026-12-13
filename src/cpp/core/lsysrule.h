// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "contextquery.h"
#include "axialtree.h"
#include "global.h"
#include "lsyscontext.h"
#include <algorithm>
#include <array>
#include <iterator>
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

namespace lpy::core {

// Keep a single repeated source per rewrite, even for nested derivations.
// Only source contexts wrap. Predecessors and newly produced contexts stay linear.
class CyclicSourceScope {
    inline static thread_local CyclicSourceScope* active_ = nullptr;
    CyclicSourceScope* previous_ = active_;
    const AxialTree& source_;
    const LsysContext* context_ = LsysContext::activeContext();
    std::shared_ptr<const AxialTree> repeated_;
public:
    explicit CyclicSourceScope(const AxialTree& source) : source_(source) { active_ = this; }
    ~CyclicSourceScope() { active_ = previous_; }
    CyclicSourceScope(const CyclicSourceScope&) = delete;

    static std::shared_ptr<const AxialTree> get(const AxialTree& source) {
        auto* scope = active_ && &active_->source_ == &source ? active_ : nullptr;
        const auto* context = scope ? scope->context_ : LsysContext::activeContext();
        if (!context || !context->isCyclic()) return {};
        if (scope && scope->repeated_) return scope->repeated_;
        auto repeated = std::make_shared<AxialTree>(source);
        repeated->append(source);
        repeated->append(source);
        if (scope) scope->repeated_ = repeated;
        return repeated;
    }
};

class RuleProduction {
    using String = AxialTree;
public:
    using Module = typename String::ModuleType;

    RuleProduction() = default;
    explicit RuleProduction(String modules) : modules_(std::move(modules)) {}

    void push_back(Module&& module) {
        if (std::holds_alternative<std::monostate>(modules_)) {
            modules_.template emplace<Module>(std::move(module));
        } else {
            if (const auto* first = std::get_if<Module>(&modules_)) {
                String sequence;
                sequence.push_back(*first);
                modules_.template emplace<String>(std::move(sequence));
            }
            std::get<String>(modules_).push_back(std::move(module));
        }
    }

    const Module* single() const { return std::get_if<Module>(&modules_); }
    const String* sequence() const { return std::get_if<String>(&modules_); }

    String takeString() && {
        if (auto* modules = std::get_if<String>(&modules_)) return std::move(*modules);
        String result;
        if (auto* module = std::get_if<Module>(&modules_)) result.push_back(std::move(*module));
        return result;
    }

private:
    std::variant<std::monostate, Module, String> modules_;
};

template<class Pattern>
struct RulePatterns {
    Pattern predecessor;
    Pattern left;
    Pattern newLeft;
    Pattern right;
    Pattern newRight;

    auto inSourceOrder() const {
        return std::array{&left, &newLeft, &predecessor, &newRight, &right};
    }
};

class LsysRule {
public:
    virtual ~LsysRule() = default;
    virtual std::unique_ptr<LsysRule> clone() const = 0;

    std::size_t getId() const { return id_; }
    void setId(std::size_t id) { id_ = id; }
    std::size_t getGroupId() const { return groupId_; }
    void setGroupId(std::size_t id) { groupId_ = id; }
    bool hasQuery() const { return hasQuery_; }
    virtual bool supportsParallelProduction() const { return false; }
    using Position = AxialTree::const_iterator;
    using AcceptPosition = std::function<bool(Position)>;
    virtual bool rewriteProduction(const AxialTree& source, Position position, AxialTree& destination,
                                   Position& end, AxialTree::IteratorMap* map, eDirection direction,
                                   const AcceptPosition& accept) const = 0;
    virtual bool isCompatible(eDirection direction) const = 0;
    virtual std::vector<std::size_t> predecessorClassIds(eDirection direction) const = 0;

protected:
    LsysRule(std::size_t id, std::size_t group, char prefix)
        : id_(id), groupId_(group), prefix_(prefix) {}

    std::size_t id_;
    std::size_t groupId_;
    char prefix_;
    bool hasQuery_ = false;
};

namespace detail {
template<class Backend, class Arguments, class Captures, class = void>
inline constexpr bool hasRuleCaptureAppender = false;

template<class Backend, class Arguments, class Captures>
inline constexpr bool hasRuleCaptureAppender<Backend, Arguments, Captures, std::void_t<
    decltype(Backend::append_captures(std::declval<Arguments&>(), std::declval<Captures>()))>> = true;
} // namespace detail

// A rule backend selects its matching engine and may override capture assembly.
template<class Backend>
class MatchingRule : public LsysRule {
public:
    using BackendType = Backend;
    using String = AxialTree;
    using Production = RuleProduction;
    using Iterator = typename String::const_iterator;
    using Matching = typename Backend::Matching;
    using Pattern = typename Matching::PatternString;
    using Patterns = RulePatterns<Pattern>;
    using Arguments = typename Matching::Arguments;
    using IteratorMap = typename Matching::IteratorMap;
    using Filter = typename Matching::Filter;
    using Query = ContextQuery<Matching>;

    Filter getConsiderFilter() const { return filter_; }
    const Pattern& predecessor() const { return patterns_.predecessor; }
    const Pattern& leftContext() const { return patterns_.left; }
    const Pattern& newLeftContext() const { return patterns_.newLeft; }
    const Pattern& rightContext() const { return patterns_.right; }
    const Pattern& newRightContext() const { return patterns_.newRight; }
    const std::vector<std::string>& formalParameters() const { return formalParameters_; }
    std::size_t nbParameters() const { return parameterCount_; }
    bool isStatic() const { return static_; }
    String getStaticProduction() const { return staticProduction_; }
    std::vector<std::size_t> predecessorClassIds(eDirection direction) const final {
        return direction == eForward ? predecessor().getFirstClassId() : predecessor().getLastClassId();
    }

    std::size_t nbContexts() const {
        return std::size_t(!leftContext().empty()) + std::size_t(!newLeftContext().empty()) +
               std::size_t(!rightContext().empty()) + std::size_t(!newRightContext().empty());
    }
    bool isContextFree() const { return nbContexts() == 0; }
    bool forwardCompatible() const { return newRightContext().empty(); }
    bool backwardCompatible() const { return newLeftContext().empty(); }
    bool isCompatible(eDirection direction) const final {
        return direction == eForward ? forwardCompatible() : backwardCompatible();
    }

    virtual bool match(const String& source, Iterator position, const String& destination,
                       Iterator& end, Arguments& arguments, IteratorMap* map = nullptr,
                       eDirection direction = eForward) const {
        if (predecessor().empty() || position == source.end() || !isCompatible(direction)) return false;

        Arguments predecessorArgs;
        auto afterPredecessor = position;
        auto lastMatched = position;
        const auto begin = source.begin();
        const auto sourceEnd = source.end();
        if (direction == eForward) {
            if (!Matching::match(position, begin, sourceEnd, predecessor().begin(), predecessor().end(),
                                 afterPredecessor, lastMatched, filter_, predecessorArgs)) return false;
        } else {
            afterPredecessor = std::next(position);
            if (!Matching::reverse_match(position, begin, sourceEnd, predecessor().rbegin(), predecessor().rend(),
                                         position, filter_, predecessorArgs)) return false;
        }

        auto left = direction == eForward ? position : position == sourceEnd ? begin : std::next(position);
        auto right = afterPredecessor;
        auto contextBegin = begin;
        auto contextEnd = sourceEnd;
        auto rightLast = lastMatched;
        auto cyclic = CyclicSourceScope::get(source);
        if (cyclic) {
            const auto length = sourceEnd - begin;
            const auto middle = cyclic->begin() + length;
            left = middle + (left - begin);
            right = middle + (right - begin);
            rightLast = middle + (lastMatched - begin);
            contextBegin = left - length;
            contextEnd = right + length;
            map = nullptr;
        }
        Arguments captures;
        if (!leftContext().empty() &&
            !Matching::left_match(left, contextBegin, contextEnd, leftContext().rbegin(), leftContext().rend(),
                                  left, filter_, captures, map)) return false;

        std::shared_ptr<String> derivedContext;
        if (direction == eForward && !newLeftContext().empty()) {
            derivedContext = std::make_shared<String>(destination);
            derivedContext->append(*position);
            const String& anchored = *derivedContext;
            auto bound = std::prev(anchored.end());
            Arguments contextArgs;
            if (!Matching::left_match(bound, anchored.begin(), anchored.end(),
                                      newLeftContext().rbegin(), newLeftContext().rend(), bound, filter_, contextArgs))
                return false;
            appendCaptures(captures, contextArgs);
        }

        appendCaptures(captures, std::move(predecessorArgs));
        if (direction == eBackward && !newRightContext().empty()) {
            derivedContext = std::make_shared<String>(destination);
            derivedContext->append(*lastMatched);
            const String& anchored = *derivedContext;
            // Supply the predecessor's scale from the same sequence, just outside the scanned range.
            const auto contextEnd = std::prev(anchored.end());
            auto anchor = contextEnd;
            auto bound = anchored.begin();
            Arguments contextArgs;
            if (!Matching::right_match(bound, anchored.begin(), contextEnd,
                                       newRightContext().begin(), newRightContext().end(), anchor, bound,
                                       filter_, contextArgs)) return false;
            appendCaptures(captures, contextArgs);
        }

        if (!rightContext().empty()) {
            Arguments contextArgs;
            if (!Matching::right_match(right, contextBegin, contextEnd, rightContext().begin(), rightContext().end(),
                                       rightLast, right, filter_, contextArgs, map)) return false;
            appendCaptures(captures, contextArgs);
        }
        MatchLocations match{contextBegin, contextEnd, left, right, rightLast, map, std::move(derivedContext), cyclic};
        prepareMatch(match);
        if (isCollectingMatch()) {
            auto& scope = *activeMatch();
            scope.query.emplace(contextBegin, contextEnd, left, right, rightLast, filter_, map);
            scope.cyclicSource = std::move(cyclic);
            scope.derivedContext = std::move(match.derivedContext);
        }
        arguments = std::move(captures);
        end = direction == eForward ? afterPredecessor : position;
        return true;
    }

    template<bool StaticProductionOnly = false, class Apply>
    bool matchAndApply(const String& source, Iterator position, const String& destination,
                       Iterator& end, IteratorMap* map, eDirection direction, Apply apply) const {
        if constexpr (StaticProductionOnly) {
            // The default executor ignores captures when inserting a static production.
            // Retain the usual scope for nested matching and for rules with contexts.
            if (static_ && !activeMatch() && isContextFree()) {
                Arguments captures;
                return match(source, position, destination, end, captures, map, direction) && apply(captures);
            }
        }
        MatchScope scope(*this);
        Arguments captures;
        if (!match(source, position, destination, end, captures, map, direction))
            return false;
        scope.collecting = false;
        return apply(captures);
    }

    bool rewriteProduction(const String& source, Iterator position, String& destination, Iterator& end,
                           IteratorMap* map, eDirection direction, const AcceptPosition& accept) const override {
        return matchAndApply(source, position, destination, end, map, direction, [&](Arguments& captures) {
            return accept(end) && applyTo(destination, captures, nullptr, direction);
        });
    }

    bool reverse_match(const String& source, Iterator position, const String& destination,
                       Iterator& end, Arguments& arguments, IteratorMap* map = nullptr) const {
        return match(source, position, destination, end, arguments, map, eBackward);
    }

    String apply(bool* applied = nullptr) const { return applyBody(nullptr, applied); }
    String apply(const Arguments& arguments, bool* applied = nullptr) const { return applyBody(&arguments, applied); }

    bool applyTo(String& destination, const Arguments& arguments, std::size_t* length = nullptr,
                 eDirection direction = eForward) const {
        if (static_) {
            insertProduction(destination, staticProduction_, length, direction);
            return true;
        }
        const auto production = execute(&arguments);
        if (!production) return false;
        if (const auto* module = production->single()) {
            const bool emit = !module->isNull();
            if (length) *length = emit ? 1 : 0;
            if (emit) destination.appendInDirection(*module, direction);
        } else if (const auto* modules = production->sequence()) {
            insertProduction(destination, *modules, length, direction);
        } else if (length) {
            *length = 0;
        }
        return true;
    }

private:
    template<class Captures>
    static void appendCaptures(Arguments& destination, Captures&& captures) {
        if constexpr (detail::hasRuleCaptureAppender<Backend, Arguments, Captures&&>)
            Backend::append_captures(destination, std::forward<Captures>(captures));
        else
            Matching::append_args(destination, std::forward<Captures>(captures));
    }

    static void insertProduction(String& destination, const String& production, std::size_t* length,
                                 eDirection direction) {
        const auto count = production.size();
        if (count && !production.begin()->isStar() && !production.begin()->isNone()) {
            if (length) *length = count;
            if (count == 1) destination.appendInDirection(*production.begin(), direction);
            else destination.appendInDirection(production, direction);
        } else if (length) {
            *length = 0;
        }
    }

public:
    String process(const String& source, eDirection direction = eForward) const {
        String destination;
        if (source.empty()) return destination;
        CyclicSourceScope cyclic(source);
        const auto begin = source.begin();
        const auto end = source.end();
        const bool forward = direction == eForward;
        for (auto position = forward ? begin : std::prev(end); position != end;) {
            auto next = position;
            if (matchAndApply(source, position, destination, next, nullptr, direction,
                              [&](const Arguments& arguments) {
                                  return next != position && applyTo(destination, arguments, nullptr, direction);
                              })) {
                position = next;
            } else {
                destination.appendInDirection(*position, direction);
                position = forward ? std::next(position) : position == begin ? end : std::prev(position);
            }
        }
        return destination;
    }

protected:
    explicit MatchingRule(std::size_t id = 0, std::size_t group = 0, char prefix = 'p')
        : LsysRule(id, group, prefix) {}

    struct MatchLocations {
        Iterator begin;
        Iterator end;
        Iterator left;
        Iterator right;
        Iterator rightLastMatch;
        IteratorMap* map;
        // Retain the derived sequence while a backend uses captures into it.
        std::shared_ptr<const String> derivedContext;
        std::shared_ptr<const String> cyclicSource;
    };

    bool isCollectingMatch() const {
        const auto* scope = activeMatch();
        return scope && scope->collecting && &scope->rule == this;
    }

    Query* currentQuery() const {
        auto* scope = activeMatch();
        return scope && &scope->rule == this && scope->query ? &*scope->query : nullptr;
    }

    virtual void prepareMatch(const MatchLocations&) const {}
    virtual std::optional<Production> execute(const Arguments* arguments) const = 0;

    // Run the language body between reset and collection of nproduce output.
    // Preserve the single-module fast path and the distinction between declining
    // and explicitly producing an empty string.
    template<class Body>
    std::optional<Production> executeProduction(Body body,
        LsysContextWithProduction* context = LsysContextWithProduction::currentProductionContext()) const {
        if (context) context->reset_nproduction();
        auto production = body();
        if (!context || !context->hasPendingProduction()) return production;
        std::optional<String> explicitModules;
        if (production) explicitModules = std::move(*production).takeString();
        return Production(context->finishProduction(std::move(explicitModules)).value());
    }

    // Hosts that expose implicit context-query functions bind the query for
    // this call, including a null query when an inner call masks an outer one.
    template<class Body>
    std::optional<Production> executeProductionWithQuery(Body body, LsysContextWithProduction& context,
                                                         Query* query) const {
        ContextQueryScope<Query> matching(context, query);
        return executeProduction(std::move(body), &context);
    }

private:
    struct MatchScope;

    static MatchScope*& activeMatch() {
        static thread_local MatchScope* scope = nullptr;
        return scope;
    }

    // The source and iterator map are only valid during the matched application.
    struct MatchScope {
        const MatchingRule& rule;
        std::optional<Query> query;
        std::shared_ptr<const String> derivedContext;
        std::shared_ptr<const String> cyclicSource;
        MatchScope* previous;
        bool collecting = true;

        explicit MatchScope(const MatchingRule& rule)
            : rule(rule), previous(activeMatch()) { activeMatch() = this; }
        ~MatchScope() { activeMatch() = previous; }
    };

protected:
    void clearRule() {
        id_ = groupId_ = 0;
        prefix_ = 'p';
        patterns_ = {};
        formalParameters_.clear();
        parameterCount_ = 0;
        hasQuery_ = static_ = false;
        staticProduction_.clear();
        filter_ = Filter{};
    }

    void refreshQueryFlag() {
        const auto hasRequest = [](const Pattern& pattern) {
            return std::any_of(pattern.begin(), pattern.end(), [](const auto& module) { return module.isRequest(); });
        };
        hasQuery_ = hasRequest(patterns_.predecessor) || hasRequest(patterns_.left) || hasRequest(patterns_.newLeft) ||
                    hasRequest(patterns_.right) || hasRequest(patterns_.newRight);
    }

    void collectFormalParameters() {
        formalParameters_.clear();
        for (const auto* pattern : patterns_.inSourceOrder()) {
            const auto names = pattern->getVarNames();
            formalParameters_.insert(formalParameters_.end(), names.begin(), names.end());
        }
        parameterCount_ = formalParameters_.size();
    }

    int redundantParameter() const {
        for (auto name = formalParameters_.begin(); name != formalParameters_.end(); ++name) {
            if (std::find(std::next(name), formalParameters_.end(), *name) != formalParameters_.end())
                return static_cast<int>(std::distance(formalParameters_.begin(), name));
        }
        return -1;
    }

    void markStatic() {
        if (static_) return;
        static_ = true;
        for (Pattern* pattern : {&patterns_.left, &patterns_.newLeft, &patterns_.predecessor,
                                 &patterns_.newRight, &patterns_.right})
            pattern->setUnnamedVariables();
        formalParameters_.clear();
        parameterCount_ = 0;
    }

    std::string formatHeader(bool quote = false) const {
        const auto text = [quote](const Pattern& pattern) {
            auto result = pattern.str();
            return quote ? "'" + result + "'" : result;
        };
        std::string result;
        if (!leftContext().empty()) result += text(leftContext()) + " < ";
        if (!newLeftContext().empty()) result += text(newLeftContext()) + " << ";
        result += text(predecessor());
        if (!newRightContext().empty()) result += " >> " + text(newRightContext());
        if (!rightContext().empty()) result += " > " + text(rightContext());
        return result;
    }

    Patterns patterns_;
    std::vector<std::string> formalParameters_;
    std::size_t parameterCount_ = 0;
    bool static_ = false;
    String staticProduction_;
    Filter filter_{};

private:
    String applyBody(const Arguments* arguments, bool* applied) const {
        if (static_) {
            if (applied) *applied = true;
            return staticProduction_;
        }
        auto production = execute(arguments);
        if (applied) *applied = production.has_value();
        return production ? std::move(*production).takeString() : String{};
    }
};

} // namespace core
