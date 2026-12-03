// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../lpy_config.h"
#include <optional>
#include <utility>

LPY_BEGIN_NAMESPACE
namespace core {

template<class Matching>
class ContextQuery {
public:
    using Iterator = typename Matching::Iterator;
    using IteratorMap = typename Matching::IteratorMap;
    using Filter = typename Matching::Filter;
    using Pattern = typename Matching::PatternString;
    using Arguments = typename Matching::Arguments;

    ContextQuery(Iterator begin, Iterator end, Iterator left, Iterator right, Iterator rightLastMatch,
                 Filter filter, IteratorMap* map)
        : begin_(begin), end_(end), left_(left), right_(right), rightLastMatch_(rightLastMatch),
          filter_(std::move(filter)), map_(map) {}

    std::optional<Arguments> left(const Pattern& pattern) {
        Arguments captures;
        if (pattern.empty()) return captures;
        auto next = left_;
        if (!Matching::left_match(left_, begin_, end_, pattern.rbegin(), pattern.rend(),
                                  next, filter_, captures, map_))
            return std::nullopt;
        left_ = next;
        return captures;
    }

    std::optional<Arguments> right(const Pattern& pattern) {
        Arguments captures;
        if (pattern.empty()) return captures;
        auto next = right_;
        auto matched = rightLastMatch_;
        if (!Matching::right_match(right_, begin_, end_, pattern.begin(), pattern.end(),
                                   matched, next, filter_, captures, map_))
            return std::nullopt;
        right_ = next;
        rightLastMatch_ = matched;
        return captures;
    }

    template<class Receive>
    static void forEachCapture(const Pattern& pattern, const Arguments& captures, Receive receive) {
        const auto names = pattern.getVarNames();
        auto value = captures.begin();
        for (auto name = names.begin(); name != names.end() && value != captures.end(); ++name, ++value)
            receive(*name, *value);
    }

private:
    Iterator begin_;
    Iterator end_;
    Iterator left_;
    Iterator right_;
    Iterator rightLastMatch_;
    Filter filter_;
    IteratorMap* map_;
};

} // namespace core
LPY_END_NAMESPACE
