// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "module.h"
#include "patternmodule.h"
#include "../core/matching.h"
#include <limits>
#include <map>

LPY_BEGIN_NAMESPACE
namespace cpp {

using MatchModule = BasicParamModule<PatternValue>;
using ModuleString = std::deque<MatchModule>;

struct IteratorCapture {
    std::size_t position;
};

struct MatchValue {
    using List = std::vector<MatchValue>;
    using Keywords = std::map<std::string, MatchValue>;
    std::variant<std::monostate, PatternValue, List, Keywords, MatchModule, IteratorCapture> value;
};

using MatchArguments = MatchValue::List;
using core::ModuleFilter;

namespace detail {

struct NativeMatching {
    using Module = MatchModule;
    using PatternModule = cpp::PatternModule;
    using PatternString = cpp::PatternString<PatternModule>;
    using Iterator = ModuleString::const_iterator;
    using IteratorMap = core::AxialIteratorMap<Iterator>;
    using Filter = const ModuleFilter*;
    using Arguments = MatchArguments;

    static bool is_args(const PatternArgument& argument) {
        const auto* capture = argument.getCapture();
        return capture && capture->isArgs();
    }
    static bool is_kwargs(const PatternArgument& argument) {
        const auto* capture = argument.getCapture();
        return capture && capture->isKwds();
    }
    static bool has_condition(const PatternArgument& argument) {
        return argument.getValue() || argument.getConstraint();
    }
    static bool is_compatible(const PatternArgument& argument, const PatternValue& value) {
        if (const auto* literal = argument.getValue()) return *literal == value;
        if (const auto* condition = argument.getConstraint()) return (*condition)(MatchValue{value});
        return argument.getCapture();
    }
    static bool is_compatible(const PatternArgument& argument, const MatchValue& value) {
        if (const auto* condition = argument.getConstraint()) return (*condition)(value);
        if (const auto* scalar = std::get_if<PatternValue>(&value.value)) return is_compatible(argument, *scalar);
        return argument.getCapture();
    }

    static MatchValue name_value(const Module& module) { return {PatternValue{module.name()}}; }
    static MatchValue empty_list() { return {MatchValue::List{}}; }
    static MatchValue missing_value() { return {}; }

    static MatchValue single_positional_pack(const Module& module, bool includeName, bool) {
        MatchValue::List values;
        values.reserve(module.size() + std::size_t(includeName));
        if (includeName) values.push_back(name_value(module));
        append_modargs(values, module.getParameterList());
        return {std::move(values)};
    }
    static MatchValue positional_values(const Module& module, std::size_t first, std::size_t last) {
        MatchValue::List values;
        values.reserve(last - first);
        for (auto index = first; index < last; ++index) values.push_back({module.getAt(index)});
        return {std::move(values)};
    }
    static MatchValue keyword_values(const Module& module, std::size_t from, bool includeName) {
        MatchValue::Keywords values;
        if (includeName) values.emplace("name", name_value(module));
        module.forEachNamedParameter([&](const std::string& name, const PatternValue& value) {
            values.insert_or_assign(name, MatchValue{value});
        }, from);
        return {std::move(values)};
    }

    static const PatternString& subpattern(const PatternArgument& argument) {
        if (const auto* pattern = argument.getSubpattern()) return *pattern;
        throw std::invalid_argument("Expected a subpattern");
    }
    static std::size_t repetition_bound(const PatternArgument& argument) {
        if (const auto* value = argument.getValue()) {
            if (const auto* bound = std::get_if<std::uint64_t>(value)) {
                if (*bound <= std::numeric_limits<std::size_t>::max()) return static_cast<std::size_t>(*bound);
            } else if (const auto* bound = std::get_if<std::int64_t>(value)) {
                if (*bound >= 0 && static_cast<std::uint64_t>(*bound) <= std::numeric_limits<std::size_t>::max())
                    return static_cast<std::size_t>(*bound);
            }
        }
        throw std::invalid_argument("Expected a nonnegative repetition bound");
    }
    static core::ModuleClassPtr captured_class(const PatternArgument& argument) { return argument.getModuleClass(); }

    static void capture_module(Iterator it, Iterator, Iterator, Arguments& captures, Filter) {
        captures.push_back({*it});
    }
    static void capture_iterator(const PatternModule& pattern, Iterator it, Iterator begin, Iterator, Arguments& captures) {
        captures.push_back({IteratorCapture{static_cast<std::size_t>(std::distance(begin, it))}});
        if (pattern.size() > 1) append_n_arg(captures, pattern.size() - 1, missing_value());
    }

    static void append_arg(Arguments& captures, const MatchValue& value) { captures.push_back(value); }
    static void append_arg_ref(Arguments& captures, const PatternValue& value) { captures.push_back({value}); }
    static void prepend_arg(Arguments& captures, const MatchValue& value) { captures.insert(captures.begin(), value); }
    static void append_args(Arguments& captures, const Arguments& values) {
        captures.insert(captures.end(), values.begin(), values.end());
    }
    static void prepend_args(Arguments& captures, const Arguments& values) {
        captures.insert(captures.begin(), values.begin(), values.end());
    }
    static void append_n_arg(Arguments& captures, std::size_t count, const MatchValue& value) {
        captures.insert(captures.end(), count, value);
    }
    static void prepend_n_arg(Arguments& captures, std::size_t count, const MatchValue& value) {
        captures.insert(captures.begin(), count, value);
    }
    static void append_modargs(Arguments& captures, const Module::ParameterList& values) {
        for (const auto& value : values) append_arg_ref(captures, value);
    }
    static Arguments fusion_args(const std::vector<Arguments>& rows) {
        Arguments captures;
        if (rows.empty()) return captures;
        for (std::size_t index = 0; index < rows.front().size(); ++index) {
            MatchValue::List column;
            column.reserve(rows.size());
            for (const auto& row : rows) column.push_back(row.at(index));
            captures.push_back({std::move(column)});
        }
        return captures;
    }
};

} // namespace detail

using MatchingEngine = core::MatchingEngine<detail::NativeMatching>;

} // namespace cpp
LPY_END_NAMESPACE
