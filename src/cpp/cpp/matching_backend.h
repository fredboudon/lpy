// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/axialtree.h"
#include "../core/matching.h"
#include "patternmodule.h"
#include <limits>
#include <map>

namespace lpy::cpp {

struct IteratorCapture {
    std::size_t position;
    std::shared_ptr<core::AxialTree> remaining;
};

struct MatchValue {
    using List = std::vector<MatchValue>;
    using Keywords = std::map<std::string, MatchValue>;
    std::variant<std::monostate, PatternValue, List, Keywords, ParamModule, IteratorCapture> value;
};

using MatchArguments = MatchValue::List;
using core::ConsiderFilter;
using core::ConsiderFilterPtr;
using core::ModuleFilter;

namespace detail {

struct MatchingBackend : core::ModuleArgumentReader<ParamModule::ParameterList> {
    using PatternModule = cpp::PatternModule;
    using PatternString = cpp::PatternString;
    using Iterator = core::AxialTree::const_iterator;
    using IteratorMap = core::AxialIteratorMap<Iterator>;
    using Filter = const ModuleFilter*;
    using Arguments = MatchArguments;

    static PatternValue argument_at(const Module& module, std::size_t index) {
        if (module.hasArgumentLayout<ParameterList>()) return arguments(module).at(index);
        PatternValue value;
        if (module.convertArgument(index, value)) return value;
        throw std::invalid_argument("Cannot convert module argument to a C++ pattern value");
    }

    static bool is_args(const PatternArgument& argument) {
        const auto* capture = argument.getCapture();
        return capture && capture->isArgs();
    }
    static bool is_kwargs(const PatternArgument& argument) {
        const auto* capture = argument.getCapture();
        return capture && capture->isKwds();
    }
    static bool ignores_value(const PatternArgument& argument) {
        const auto* capture = argument.getCapture();
        return capture && !capture->isNamed() && !argument.getConstraint();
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

    static MatchValue pack_positional(Arguments&& values, bool) { return {std::move(values)}; }
    static MatchValue make_keyword_pack() { return {MatchValue::Keywords{}}; }
    static void set_keyword(MatchValue& pack, const std::string& name, MatchValue value) {
        std::get<MatchValue::Keywords>(pack.value).insert_or_assign(name, std::move(value));
    }
    static void set_keyword(MatchValue& pack, const std::string& name, PatternValue value) {
        set_keyword(pack, name, MatchValue{std::move(value)});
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

    static MatchValue module_value(Iterator it, Iterator, Iterator, Filter) {
        return {ParamModule(*it)};
    }
    static MatchValue iterator_value(Iterator it, Iterator begin, Iterator end) {
        return {IteratorCapture{static_cast<std::size_t>(std::distance(begin, it)),
                                std::make_shared<core::AxialTree>(it, end)}};
    }

    static void append_arg(Arguments& captures, const MatchValue& value) { captures.push_back(value); }
    static void append_arg_ref(Arguments& captures, const PatternValue& value) { captures.push_back({value}); }
    static void prepend_arg(Arguments& captures, const MatchValue& value) { captures.insert(captures.begin(), value); }
    static void append_args(Arguments& captures, const Arguments& values) {
        captures.insert(captures.end(), values.begin(), values.end());
    }
    static void append_args(Arguments& captures, Arguments&& values) {
        if (captures.empty()) captures = std::move(values);
        else append_args(captures, values);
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
    static void append_modargs(Arguments& captures, const ParameterList& values) {
        for (const auto& value : values) append_arg_ref(captures, value);
    }
    static std::size_t capture_count(const Arguments& captures) { return captures.size(); }
    static const MatchValue& capture_at(const Arguments& captures, std::size_t index) { return captures.at(index); }
};

using NativeMatching = MatchingBackend;

} // namespace detail

} // namespace lpy::cpp

namespace lpy::core {

// The native SDK and Python bindings use the defaults owned by lpy-cpp.
template<>
LPY_CPP_API std::atomic<MatchingModes::eModuleMatchingMethod>
    MatchingEngine<cpp::detail::MatchingBackend>::moduleMethod_;
template<>
LPY_CPP_API std::atomic<MatchingModes::eStringMatchingMethod>
    MatchingEngine<cpp::detail::MatchingBackend>::stringMethod_;
template<>
LPY_CPP_API std::atomic<bool> MatchingEngine<cpp::detail::MatchingBackend>::inheritance_;

} // namespace lpy::core
