// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "axialsequence.h"
#include "global.h"
#include <algorithm>

namespace lpy::core {

class AxialTree : public AxialSequence<ParamModule> {
public:
    using AxialSequence::AxialSequence;

    std::pair<const_iterator, const_iterator> iterators(int first, int stop) const {
        const_iterator begin, end;
        getValidIterators(first, stop, begin, end);
        return {begin, end};
    }

    void appendInDirection(const ParamModule& module, eDirection direction) {
        if (direction == eForward) push_back(module);
        else push_front(module);
    }
    void appendInDirection(const AxialTree& production, eDirection direction) {
        if (direction == eForward) append(production);
        else prepend(production);
    }

    std::size_t count(const std::string& name) const {
        return std::count_if(begin(), end(), [&](const auto& module) { return module.name() == name; });
    }
    std::size_t count(const std::string& name, std::size_t arity) const {
        return std::count_if(begin(), end(), [&](const auto& module) {
            return module.name() == name && module.size() == arity;
        });
    }
    std::size_t count(const ParamModule& module) const { return count(module.name(), module.size()); }

    template<class Predicate>
    const_iterator findPosition(const_iterator first, const_iterator stop, Predicate matches) const {
        for (; first < stop; ++first) if (matches(first)) return first;
        return end();
    }
    const_iterator find(const std::string& name, const_iterator first, const_iterator stop) const {
        return findPosition(first, stop, [&](auto pos) { return pos->name() == name; });
    }
    const_iterator find(const std::string& name, std::size_t arity, const_iterator first, const_iterator stop) const {
        return findPosition(first, stop, [&](auto pos) { return pos->name() == name && pos->size() == arity; });
    }
    const_iterator find(const std::string& name) const { return find(name, begin(), end()); }
    const_iterator find(const std::string& name, const_iterator first) const { return find(name, first, end()); }
    const_iterator find(const std::string& name, std::size_t arity) const { return find(name, arity, begin(), end()); }
    const_iterator find(const std::string& name, std::size_t arity, const_iterator first) const {
        return find(name, arity, first, end());
    }

    // match advances next past a consumed predecessor. Empty matches consume no modules.
    template<class Match>
    AxialTree replaceMatches(const AxialTree& replacement, Match match) const {
        AxialTree result;
        auto unchanged = begin();
        for (auto pos = begin(); pos != end();) {
            auto next = pos;
            if (match(pos, next) && next != pos) {
                result.push_back(unchanged, pos);
                result.append(replacement);
                unchanged = pos = next;
            } else ++pos;
        }
        result.push_back(unchanged, end());
        return result;
    }
};

} // namespace lpy::core
