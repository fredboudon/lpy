// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lsyscontext.h"
#include "../core/lsysrule.h"
#include <functional>

namespace lpy::cpp {
namespace detail {

struct RuleBackend {
    using String = AxialTree;
    using Pattern = cpp::PatternString;
    using Matching = MatchingEngine;
    using Arguments = MatchArguments;
    using IteratorMap = Matching::IteratorMap;
    using Filter = Matching::Filter;

    static void append_captures(Arguments& destination, const Arguments& captures) {
        NativeMatching::append_args(destination, captures);
    }
    static void append_captures(Arguments& destination, Arguments&& captures) {
        NativeMatching::append_args(destination, std::move(captures));
    }
    static void insert_module(String& destination, const core::ParamModule& module, eDirection direction) {
        if (direction == eForward) destination.push_back(module);
        else destination.push_front(module);
    }
    static void insert_production(String& destination, const String& production, eDirection direction) {
        if (direction == eForward) destination.append(production);
        else destination.prepend(production);
    }
};

} // namespace detail

class LsysRule : public core::LsysRule<detail::RuleBackend> {
    using Base = core::LsysRule<detail::RuleBackend>;

public:
    // An empty string consumes the predecessor. std::nullopt declines the match.
    using Body = std::function<std::optional<AxialTree>(const MatchArguments&)>;
    using ContextBody = std::function<std::optional<AxialTree>(const MatchArguments&, Query*)>;

    LsysRule(Pattern predecessor, Body body, std::size_t id = 0, std::size_t group = 0, char prefix = 'p')
        : LsysRule(Patterns{std::move(predecessor), {}, {}, {}, {}}, std::move(body), id, group, prefix) {}

    LsysRule(Patterns patterns, Body body, std::size_t id = 0, std::size_t group = 0, char prefix = 'p')
        : LsysRule(std::move(patterns), withContext(std::move(body)), id, group, prefix) {}

    LsysRule(Pattern predecessor, ContextBody body, std::size_t id = 0, std::size_t group = 0, char prefix = 'p')
        : LsysRule(Patterns{std::move(predecessor), {}, {}, {}, {}}, std::move(body), id, group, prefix) {}

    LsysRule(Patterns patterns, ContextBody body, std::size_t id = 0, std::size_t group = 0, char prefix = 'p')
        : LsysRule(std::move(patterns), withProduction(std::move(body)), id, group, prefix) {}

private:
    using ProductionBody = std::function<std::optional<Production>(const MatchArguments&, Query*)>;

    LsysRule(Patterns patterns, ProductionBody body, std::size_t id, std::size_t group, char prefix)
        : Base(id, group, prefix), body_(std::move(body)) {
        if (!body_) throw std::invalid_argument("A rule needs a body");
        if (patterns.predecessor.empty()) throw std::invalid_argument("A rule needs a predecessor");
        if (!patterns.newLeft.empty() && !patterns.newRight.empty())
            throw std::invalid_argument("A rule cannot have both a new left and a new right context");
        patterns_ = std::move(patterns);
        refreshQueryFlag();
        collectFormalParameters();
        if (const auto duplicate = redundantParameter(); duplicate != -1)
            throw std::invalid_argument("Duplicate rule parameter '" + formalParameters_[duplicate] + "'");
    }

public:
    void consider(Filter filter) {
        if (filter != ownedFilter_.get()) ownedFilter_.reset();
        filter_ = filter;
    }

    void consider(std::shared_ptr<const ModuleFilter> filter) {
        filter_ = filter.get();
        ownedFilter_ = std::move(filter);
    }
    std::string name() const { return formatHeader(); }

private:
    friend class Lsystem;

    void setStaticProduction(AxialTree production) {
        markStatic();
        staticProduction_ = std::move(production);
    }

    static ContextBody withContext(Body body) {
        if (!body) return {};
        return [body = std::move(body)](const MatchArguments& arguments, Query*) { return body(arguments); };
    }

    static ProductionBody withProduction(ContextBody body) {
        if (!body) return {};
        return [body = std::move(body)](const MatchArguments& arguments, Query* query) -> std::optional<Production> {
            if (auto result = body(arguments, query)) return Production(std::move(*result));
            return std::nullopt;
        };
    }

    std::optional<Production> execute(const MatchArguments* arguments) const override {
        const MatchArguments empty;
        const auto& captures = arguments ? *arguments : empty;
        if (captures.size() != nbParameters()) throw std::invalid_argument("Incorrect number of rule arguments");
        auto* context = LsysContext::current();
        if (context) context->reset_nproduction();
        auto production = body_(captures, currentQuery());
        if (!context || !context->hasPendingProduction()) return production;
        std::optional<AxialTree> modules;
        if (production) modules = std::move(*production).takeString();
        return Production(context->finishProduction(std::move(modules)).value());
    }

    ProductionBody body_;
    std::shared_ptr<const ModuleFilter> ownedFilter_;
};

} // namespace lpy::cpp
