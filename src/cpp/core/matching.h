// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "axialtree.h"
#include "module.h"
#include "matching_tmpl.h"
#include "matchingmodes.h"
#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace lpy::core {

template<class List>
struct ModuleArgumentReader {
    using Module = core::ParamModule;
    using ParameterList = List;

    static const ParameterList& arguments(const Module& module) {
        return module.readArguments<ParameterList>();
    }
    static decltype(auto) argument_at(const Module& module, std::size_t index) {
        return arguments(module).at(index);
    }
};

// Defaults for a backend with sequence-based captures and fixed-arity patterns.
// Override the advanced operations for the pattern forms the backend supports.
template<class Pattern, class Captures>
struct MatchingBackendDefaults {
    using PatternString = Pattern;
    using PatternModule = typename Pattern::value_type;
    using Variable = typename PatternModule::ParameterType;
    using Iterator = AxialTree::const_iterator;
    using IteratorMap = AxialTree::IteratorMap;
    using Filter = ConsiderFilterPtr;
    using Arguments = Captures;
    using Value = typename Captures::value_type;

    static bool is_args(const Variable& variable) { return variable.isArgs(); }
    static bool is_kwargs(const Variable& variable) { return variable.isKwds(); }
    static bool ignores_value(const Variable& variable) { return !variable.isNamed(); }
    static bool has_condition(const Variable&) { return false; }
    static bool is_compatible(const Variable&, const Value&) { return true; }

    static std::size_t capture_count(const Arguments& captures) { return captures.size(); }
    static const Value& capture_at(const Arguments& captures, std::size_t index) { return captures.at(index); }
    static void append_arg(Arguments& captures, const Value& value) { captures.push_back(value); }
    static void append_arg_ref(Arguments& captures, const Value& value) { append_arg(captures, value); }
    static void append_args(Arguments& captures, const Arguments& values) {
        captures.insert(captures.end(), values.begin(), values.end());
    }
    static void prepend_args(Arguments& captures, const Arguments& values) {
        captures.insert(captures.begin(), values.begin(), values.end());
    }
    static void append_n_arg(Arguments& captures, std::size_t count, const Value& value) {
        captures.insert(captures.end(), count, value);
    }

    static const Pattern& subpattern(const Variable&) { unsupported("subpatterns"); }
    static std::size_t repetition_bound(const Variable&) { unsupported("repetitions"); }
    static ModuleClassPtr captured_class(const Variable&) { unsupported("module captures"); }
    static Value module_value(Iterator, Iterator, Iterator, const Filter&) { unsupported("module captures"); }
    static Value iterator_value(Iterator, Iterator, Iterator) { unsupported("iterator captures"); }
    static Value empty_list() { unsupported("repetition captures"); }
    static Value missing_value() { unsupported("alternative captures"); }
    static Value single_positional_pack(const ParamModule&, bool, bool) { unsupported("positional packs (*args)"); }
    static Value positional_values(const ParamModule&, std::size_t, std::size_t) { unsupported("positional packs (*args)"); }
    static Value keyword_values(const ParamModule&, std::size_t, bool) { unsupported("keyword packs (**kwargs)"); }
    static Arguments fusion_args(const std::vector<Arguments>&) { unsupported("repetition captures"); }

private:
    [[noreturn]] static void unsupported(const char* feature) {
        throw std::logic_error(std::string("The matching backend does not support ") + feature);
    }
};

namespace detail {
template<class Backend, class = void>
inline constexpr bool usesMatchingPackBuilders = false;

template<class Backend>
inline constexpr bool usesMatchingPackBuilders<Backend, std::void_t<
    decltype(Backend::pack_positional(std::declval<typename Backend::Arguments&&>(), false)),
    decltype(Backend::make_keyword_pack())>> = true;

template<class Backend, class = void>
inline constexpr bool usesMatchingRepetitionBuilder = false;

template<class Backend>
inline constexpr bool usesMatchingRepetitionBuilder<Backend, std::void_t<
    decltype(Backend::pack_positional(std::declval<typename Backend::Arguments&&>(), false)),
    decltype(Backend::capture_count(std::declval<const typename Backend::Arguments&>())),
    decltype(Backend::capture_at(std::declval<const typename Backend::Arguments&>(), std::size_t{}))>> = true;

template<class Captures, class = void>
inline constexpr bool canReserveMatchingCaptures = false;

template<class Captures>
inline constexpr bool canReserveMatchingCaptures<Captures,
    std::void_t<decltype(std::declval<Captures&>().reserve(std::size_t{}))>> = true;

template<class Captures>
void reserveMatchingCaptures(Captures& captures, std::size_t count) {
    if constexpr (canReserveMatchingCaptures<Captures>) captures.reserve(count);
}
} // namespace detail

// The backend supplies value conversions and language-specific capture objects.
// Traversal, arity, argument positions and capture ordering are shared.
template<class Backend>
class MatchingEngine : public MatchingModes {
public:
    using Module = core::ParamModule;
    using PatternString = typename Backend::PatternString;
    using PatternIterator = typename PatternString::const_iterator;
    using ReversePatternIterator = typename PatternString::const_reverse_iterator;
    using PatternModule = typename Backend::PatternModule;
    using Iterator = typename Backend::Iterator;
    using IteratorMap = typename Backend::IteratorMap;
    using Filter = typename Backend::Filter;
    using Arguments = typename Backend::Arguments;

    template<class Captures>
    static void append_args(Arguments& destination, Captures&& captures) {
        Backend::append_args(destination, std::forward<Captures>(captures));
    }

    static void setModuleMatchingMethod(eModuleMatchingMethod method) { moduleMethod_ = method; }
    static eModuleMatchingMethod getModuleMatchingMethod() {
        return static_cast<eModuleMatchingMethod>(MatchingOverrides::effective(MatchingOverrides::Module, moduleMethod_.load(std::memory_order_relaxed)));
    }
    static void setStringMatchingMethod(eStringMatchingMethod method) { stringMethod_ = method; }
    static eStringMatchingMethod getStringMatchingMethod() {
        return static_cast<eStringMatchingMethod>(MatchingOverrides::effective(MatchingOverrides::String, stringMethod_.load(std::memory_order_relaxed)));
    }
    static void setInheritanceModuleMatchingActivated(bool enabled) { inheritance_ = enabled; }
    static bool isInheritanceModuleMatchingActivated() {
        return MatchingOverrides::effective(MatchingOverrides::Inheritance, inheritance_.load(std::memory_order_relaxed)) != 0;
    }

    static bool compatible_classes(const ModuleClassPtr& module, const ModuleClassPtr& pattern) {
        return pattern && (pattern->kind() == ModuleKind::Star ||
            (module && (isInheritanceModuleMatchingActivated() ? module->issubclass(pattern) : module == pattern)));
    }

    static bool module_match(const Module& module, const PatternModule& pattern, Arguments& captures) {
        return module_match(module, pattern, captures, getModuleMatchingMethod());
    }

    static bool module_match(const Module& module, const PatternModule& pattern, Arguments& captures,
                             eModuleMatchingMethod method) {
        const bool sameClass = isInheritanceModuleMatchingActivated() ? module.isinstance(pattern.getClass()) : module.sameName(pattern);
        if (method == eMSimple) {
            if (!sameClass || module.size() != pattern.size()) return false;
            for (std::size_t i = 0; i < module.size(); ++i) Backend::append_arg_ref(captures, Backend::argument_at(module, i));
            return true;
        }

        const bool wildcard = pattern.isStar();
        if (!wildcard && !sameClass) return false;
        if (pattern.empty()) return wildcard || module.empty();

        const bool constraints = method != eMWithStar;
        const auto patternSize = pattern.size();
        const auto moduleSize = module.size();
        const auto& last = pattern.getAt(patternSize - 1);
        const bool keywords = Backend::is_kwargs(last);
        const bool lastArgs = Backend::is_args(last);
        const bool precedingArgs = keywords && patternSize > 1 && Backend::is_args(pattern.getAt(patternSize - 2));
        const bool positionalPack = lastArgs || precedingArgs;
        const bool packsOnly = (patternSize == 1 && (lastArgs || keywords)) || (patternSize == 2 && precedingArgs);
        const bool captureName = wildcard && !packsOnly;
        const auto firstFixed = std::size_t(captureName);
        const auto fixed = patternSize - firstFixed - std::size_t(positionalPack) - std::size_t(keywords);

        if (fixed > moduleSize || (!positionalPack && !keywords && fixed != moduleSize)) return false;
        const auto named = keywords ? module.getNamedParameterNb() : 0;
        if (keywords && packsOnly && (named > moduleSize || (!positionalPack && named != moduleSize))) return false;
        const auto firstNamed = keywords && detail::usesMatchingPackBuilders<Backend>
            ? std::min(module.getFirstNamedParameter(), moduleSize) : moduleSize - std::min(moduleSize, named);
        const auto endNamed = firstNamed + std::min(named, moduleSize - firstNamed);
        if (keywords && !positionalPack && fixed < moduleSize && (fixed < firstNamed || endNamed < moduleSize))
            return false;

        Arguments matched;
        if (captureName && needs_value(pattern.getAt(0), constraints)) {
            if (!capture_value(pattern.getAt(0), Backend::name_value(module), constraints, matched)) return false;
        }
        for (std::size_t index = 0; index < fixed; ++index) {
            const auto& variable = pattern.getAt(firstFixed + index);
            // Static successors discard plain captures, but constraints still execute.
            if (constraints && Backend::ignores_value(variable)) continue;
            const auto& value = Backend::argument_at(module, index);
            if (constraints && !Backend::is_compatible(variable, value)) return false;
            if (!constraints || variable.isNamed()) Backend::append_arg_ref(matched, value);
        }
        if (positionalPack) {
            const auto& variable = pattern.getAt(patternSize - 1 - std::size_t(precedingArgs));
            if (needs_value(variable, constraints)) {
                const auto values = positional_pack(module, fixed, firstNamed, endNamed,
                                                    patternSize == 1, wildcard, constraints);
                if (!capture_value(variable, values, constraints, matched))
                    return false;
            }
        }
        if (keywords && needs_value(last, constraints)) {
            if (!capture_value(last, keyword_pack(module, fixed, firstNamed, wildcard && packsOnly), constraints, matched))
                return false;
        }
        Backend::append_args(captures, std::move(matched));
        return true;
    }

    static bool match(Iterator start, Iterator begin, Iterator end, PatternIterator first, PatternIterator last,
                      Iterator& next, Iterator& matched, const Filter& filter, Arguments& captures) {
        return StringMatcher<matching::StringNext>::match(start, begin, end, first, last, next, matched, filter, captures);
    }

    static bool reverse_match(Iterator start, Iterator begin, Iterator end,
                              ReversePatternIterator first, ReversePatternIterator last,
                              Iterator& next, const Filter& filter, Arguments& captures) {
        return StringReverseMatcher<matching::StringPrevious>::match(start, begin, end, first, last, next, filter, captures);
    }

    static bool right_match(Iterator start, Iterator begin, Iterator end, PatternIterator first, PatternIterator last,
                            Iterator& matched, Iterator& next, const Filter& filter, Arguments& captures,
                            IteratorMap* map = nullptr) {
        return right_match(start, begin, end, first, last, matched, next, filter, captures, map, getStringMatchingMethod());
    }

    static bool right_match(Iterator start, Iterator begin, Iterator end, PatternIterator first, PatternIterator last,
                            Iterator& matched, Iterator& next, const Filter& filter, Arguments& captures,
                            IteratorMap* map, eStringMatchingMethod method) {
        switch (method) {
        case eString:
            return StringMatcher<matching::GetNext>::match(start, begin, end, first, last, next, matched, filter, captures);
        case eMScaleAxialTree:
            return TreeRightMatcher<matching::GetScaleSuccessor>::match(start, begin, end, first, last, matched, next, filter, captures, map);
        case eMLevelAxialTree:
            return TreeRightMatcher<matching::GetLevelSuccessor>::match(start, begin, end, first, last, matched, next, filter, captures, map);
        default:
            return TreeRightMatcher<matching::GetNext>::match(start, begin, end, first, last, matched, next, filter, captures, map);
        }
    }

    static bool left_match(Iterator start, Iterator begin, Iterator end, ReversePatternIterator first,
                           ReversePatternIterator last, Iterator& next, const Filter& filter, Arguments& captures,
                           IteratorMap* map = nullptr) {
        return left_match(start, begin, end, first, last, next, filter, captures, map, getStringMatchingMethod());
    }

    static bool left_match(Iterator start, Iterator begin, Iterator end, ReversePatternIterator first,
                           ReversePatternIterator last, Iterator& next, const Filter& filter, Arguments& captures,
                           IteratorMap* map, eStringMatchingMethod method) {
        switch (method) {
        case eString: {
            using Previous = matching::StringPrevious<Iterator, ReversePatternIterator, IteratorMap>;
            start = Previous::next(start, first, begin, end, filter);
            if (!reverse_match(start, begin, end, first, last, next, filter, captures)) return false;
            if (next != end) ++next;
            return true;
        }
        case eMScaleAxialTree:
            return TreeLeftMatcher<matching::GetScalePredecessor, matching::GetPrevious>::match(start, begin, end, first, last, next, filter, captures, map);
        case eMLevelAxialTree:
            return TreeLeftMatcher<matching::GetLevelPredecessor, matching::GetPrevious>::match(start, begin, end, first, last, next, filter, captures, map);
        default:
            return TreeLeftMatcher<matching::GetFather, matching::GetPrevious>::match(start, begin, end, first, last, next, filter, captures, map);
        }
    }

private:
    inline static std::atomic<eModuleMatchingMethod> moduleMethod_ = eDefaultModuleMatching;
    inline static std::atomic<eStringMatchingMethod> stringMethod_ = eDefaultStringMatching;
    inline static std::atomic<bool> inheritance_ = false;

    using Variable = typename PatternModule::ParameterType;

    static auto positional_pack(const Module& module, std::size_t fixed, std::size_t firstNamed,
                                std::size_t endNamed, bool single, bool wildcard, bool constraints) {
        if constexpr (detail::usesMatchingPackBuilders<Backend>) {
            Arguments values;
            const auto size = module.size();
            const auto namedCount = endNamed - std::max(firstNamed, std::min(fixed, endNamed));
            detail::reserveMatchingCaptures(values, size - fixed - namedCount + std::size_t(single && wildcard));
            if (single && wildcard) Backend::append_arg(values, Backend::name_value(module));
            for (std::size_t index = fixed; index < size; ++index) {
                if (index < firstNamed || index >= endNamed)
                    Backend::append_arg_ref(values, Backend::argument_at(module, index));
            }
            return Backend::pack_positional(std::move(values), single && (wildcard || constraints));
        } else {
            // Existing backend traits can still supply the complete pack.
            if (single) return Backend::single_positional_pack(module, wildcard, constraints);
            return Backend::positional_values(module, fixed, std::max(fixed, firstNamed));
        }
    }

    static auto keyword_pack(const Module& module, std::size_t fixed, std::size_t firstNamed, bool includeName) {
        if constexpr (detail::usesMatchingPackBuilders<Backend>) {
            auto values = Backend::make_keyword_pack();
            if (includeName) Backend::set_keyword(values, "name", Backend::name_value(module));
            const auto size = module.size();
            module.forEachNamedPosition([&](const std::string& name, std::size_t index) {
                if (index >= fixed && index < size)
                    Backend::set_keyword(values, name, Backend::argument_at(module, index));
            }, fixed - std::min(fixed, firstNamed));
            return values;
        } else {
            return Backend::keyword_values(module, fixed - std::min(fixed, firstNamed), includeName);
        }
    }

    static bool needs_value(const Variable& variable, bool constraints) {
        return !constraints || variable.isNamed() || Backend::has_condition(variable);
    }

    template<class Value>
    static bool capture_value(const Variable& variable, const Value& value, bool constraints, Arguments& captures) {
        if (constraints && !Backend::is_compatible(variable, value)) return false;
        if (!constraints || variable.isNamed()) Backend::append_arg(captures, value);
        return true;
    }

    template<class PIterator>
    static bool process_get_module(PIterator pattern, Iterator it, Iterator begin, Iterator end,
                                   Arguments& captures, const Filter& filter) {
        if (it == end || pattern->size() < 2 || !compatible_classes(it->getClass(), Backend::captured_class(pattern->getAt(1))))
            return false;
        const auto value = Backend::module_value(it, begin, end, filter);
        const auto& variable = pattern->getAt(0);
        if (Backend::has_condition(variable) && !Backend::is_compatible(variable, value)) return false;
        Backend::append_arg(captures, value);
        return true;
    }

    static bool capture_iterator(const PatternModule& pattern, Iterator it, Iterator begin, Iterator end,
                                 Arguments& captures) {
        if (pattern.empty()) return true;
        const auto value = Backend::iterator_value(it, begin, end);
        const auto& variable = pattern.getAt(0);
        if (Backend::has_condition(variable) && !Backend::is_compatible(variable, value)) return false;
        if (variable.isNamed()) Backend::append_arg(captures, value);
        if (pattern.size() > 1) Backend::append_n_arg(captures, pattern.size() - 1, Backend::missing_value());
        return true;
    }

    static Arguments repetition_captures(const std::vector<Arguments>& rows) {
        if constexpr (detail::usesMatchingRepetitionBuilder<Backend>) {
            Arguments captures;
            const auto columns = Backend::capture_count(rows.front());
            if (std::any_of(rows.begin() + 1, rows.end(), [&](const Arguments& row) {
                    return Backend::capture_count(row) < columns;
                }))
                throw std::out_of_range("Inconsistent repetition capture widths");

            detail::reserveMatchingCaptures(captures, columns);
            for (std::size_t index = 0; index < columns; ++index) {
                Arguments column;
                detail::reserveMatchingCaptures(column, rows.size());
                for (const auto& row : rows) Backend::append_arg(column, Backend::capture_at(row, index));
                Backend::append_arg(captures, Backend::pack_positional(std::move(column), false));
            }
            return captures;
        } else {
            return Backend::fusion_args(rows);
        }
    }

    template<bool Reverse, class TryMatch>
    static bool match_subpatterns(const PatternModule& pattern, TryMatch tryMatch, Arguments& captures) {
        Arguments matched;
        if (pattern.isRepExp()) {
            const auto& repeated = Backend::subpattern(pattern.getAt(0));
            const auto minimum = pattern.size() > 1 ? Backend::repetition_bound(pattern.getAt(1)) : 0;
            const auto maximum = pattern.size() == 3 ? Backend::repetition_bound(pattern.getAt(2))
                                : pattern.size() == 2 ? minimum : 1000;
            std::vector<Arguments> rows;
            for (std::size_t iteration = 0; iteration < maximum; ++iteration) {
                Arguments row;
                if (!tryMatch(repeated, row, true)) break;
                rows.push_back(std::move(row));
            }
            if (rows.size() < minimum) return false;
            if (rows.empty()) Backend::append_n_arg(matched, repeated.getVarNb(), Backend::empty_list());
            else {
                if constexpr (Reverse) std::reverse(rows.begin(), rows.end());
                matched = repetition_captures(rows);
            }
        } else {
            bool found = false;
            for (std::size_t index = 0; index < pattern.size(); ++index) {
                const auto& alternative = Backend::subpattern(pattern.getAt(index));
                Arguments branch;
                if (!found && tryMatch(alternative, branch, false)) {
                    Backend::append_args(matched, branch);
                    found = true;
                } else Backend::append_n_arg(matched, alternative.getVarNb(), Backend::missing_value());
            }
            if (!found) return false;
        }
        if constexpr (Reverse) Backend::prepend_args(captures, matched);
        else Backend::append_args(captures, matched);
        return true;
    }

    template<class Matcher>
    struct RegExpMatcher {
        using PIterator = typename Matcher::PIterator;

        static bool match(Iterator start, Iterator begin, Iterator end, PIterator pattern,
                          Iterator& lastMatched, Iterator& next, const Filter& filter,
                          Arguments& captures, IteratorMap* map) {
            auto cursor = start;
            auto matched = lastMatched;
            auto tryMatch = [&](const PatternString& nested, Arguments& arguments, bool repeating) {
                auto candidate = cursor;
                auto last = matched;
                if constexpr (Matcher::linear) {
                    if (!Matcher::match(cursor, begin, end, nested.begin(), nested.end(), candidate, last,
                                        filter, arguments, map)) return false;
                } else {
                    if (!Matcher::match(cursor, begin, end, nested.begin(), nested.end(), last, candidate,
                                        filter, arguments, map)) return false;
                    if (repeating) {
                        last = candidate;
                        if (candidate != end) ++candidate;
                    }
                }
                cursor = candidate;
                matched = last;
                return true;
            };
            if (!match_subpatterns<false>(*pattern, tryMatch, captures)) return false;
            next = cursor;
            lastMatched = matched;
            return true;
        }

        static bool reverse_match(Iterator start, Iterator begin, Iterator end, PIterator pattern,
                                  Iterator& next, const Filter& filter, Arguments& captures, IteratorMap* map) {
            auto cursor = start;
            auto tryMatch = [&](const PatternString& nested, Arguments& arguments, bool) {
                auto candidate = cursor;
                if (!Matcher::match(cursor, begin, end, nested.rbegin(), nested.rend(), candidate,
                                    filter, arguments, map)) return false;
                cursor = candidate;
                return true;
            };
            if (!match_subpatterns<true>(*pattern, tryMatch, captures)) return false;
            next = cursor;
            return true;
        }
    };

    template<template<class, class, class> class _NextElement>
    struct StringMatcher
    {
        static constexpr bool linear = true;
        using PIterator = PatternIterator;
        typedef _NextElement<Iterator,PIterator,IteratorMap> Next;
        typedef StringMatcher<_NextElement> MType;

        static bool match(Iterator matching_start, Iterator  string_beg, Iterator  string_end,
                          PIterator pattern_begin, PIterator  pattern_end,
                          Iterator& matching_end, Iterator& last_matched, const Filter& filter,
                          Arguments& params, IteratorMap* iteratormap = nullptr)
        {
            Iterator it = matching_start;
            Iterator pit = it;
            Arguments lp;
            for (PIterator it2 = pattern_begin; it2 != pattern_end; ++it2){
                if (it2->isGetIterator()) {
                    if (!capture_iterator(*it2, it, string_beg, string_end, lp)) return false;
                    continue;
                }
                if (it2->isRE()) {
                    if (!RegExpMatcher<MType>::match(it, string_beg, string_end, it2, pit, it, filter, lp, iteratormap))
                        return false;
                    continue;
                }
                if (it == string_end) return false;
                if(it2->isGetModule()){ if(!process_get_module(it2,it,string_beg,string_end,lp, filter)) return false; }
                else if (!module_match(*it, *it2, lp)) return false;
                pit = it;
                it = Next::next(it,it2,string_end,filter,iteratormap);
            }
            params = std::move(lp);
            matching_end = it;
            last_matched = pit;
            return true;
        }
    };

    template<template<class, class, class> class PreviousElement>
    struct StringReverseMatcher
    {
        using PIterator = ReversePatternIterator;
        typedef PreviousElement<Iterator,PIterator,IteratorMap> Previous;
        typedef StringReverseMatcher<PreviousElement> MType;

        static bool match(Iterator matching_start, Iterator  string_begin, Iterator  string_end,
                          PIterator pattern_rbegin, PIterator  pattern_rend,
                          Iterator& matching_end, const Filter& filter, Arguments& params, IteratorMap* iteratormap = nullptr)
        {
            Iterator it = matching_start;
            PIterator it2 = pattern_rbegin;
            Arguments lp;

            if (it == string_end) {
                size_t d = std::distance( pattern_rbegin, pattern_rend);
                if (d == 0) return true;
                Arguments lp;
                while (it2 != pattern_rend && it2->isNone()) ++it2;
                while (it2 != pattern_rend && (it2->isRE() || it2->isGetIterator())){
                    Arguments lmp;
                    if (it2->isGetIterator()) {
                        if (!capture_iterator(*it2, it, string_begin, string_end, lmp)) return false;
                    }
                    else if(!RegExpMatcher<MType>::reverse_match(it,string_begin,string_end,it2,it,filter,lmp,iteratormap))
                        return false;
                    Backend::prepend_args(lp,lmp);
                    ++it2;
                    while (it2 != pattern_rend && it2->isNone()) ++it2;
                }
                if (it2 != pattern_rend) return false;

                params = lp;
                return true;
            }

            for (PIterator it2 = pattern_rbegin; it2 != pattern_rend; ){
                if (it2->isGetIterator()) {
                    Arguments lmp;
                    if (!capture_iterator(*it2, it, string_begin, string_end, lmp)) return false;
                    Backend::prepend_args(lp, lmp);
                    ++it2;
                }
                else if( it2->isRE() ) {
                    if(!RegExpMatcher<MType>::reverse_match(it,string_begin,string_end,it2,it,filter,lp,iteratormap))return false;
                    ++it2;
                }
                else {
                    if (it == string_end) return false;
                    Arguments lmp;
                    if(it2->isGetModule()){ if(!process_get_module(it2,it,string_begin,string_end,lmp, filter)) return false;  }
                    else if(!module_match(*it,*it2,lmp)) return false;
                    Backend::prepend_args(lp,lmp);
                    ++it2;
                    if (it2 != pattern_rend){
                        it = Previous::next(it,it2,string_begin,string_end,filter,iteratormap);
                    }
                    else

                        it = Previous::next(it,it2-1,string_begin,string_end, filter, iteratormap);
                }
            }
            params = lp;
            matching_end = it;
            return true;
        }
    };

    template<template<class, class, class> class FatherElement, template<class, class, class> class PreviousElement>
    struct TreeLeftMatcher
    {
        using PIterator = ReversePatternIterator;
        typedef FatherElement<Iterator, PIterator, IteratorMap> Father;
        typedef PreviousElement<Iterator, PIterator, IteratorMap> Previous;
        typedef TreeLeftMatcher<FatherElement,PreviousElement> MType;

        static bool match(Iterator matching_start, Iterator  string_begin, Iterator  string_end,
            PIterator pattern_rbegin, PIterator  pattern_rend, Iterator& matching_end, const Filter& filter,
            Arguments& params, IteratorMap* iteratormap = nullptr)
        {
            Iterator it = matching_start;
            PIterator it2 = pattern_rbegin;

            if (it == string_begin) {
                size_t d = std::distance( pattern_rbegin, pattern_rend);
                if (d == 0) return true;
                Arguments lp;
                while (it2 != pattern_rend && it2->isNone()) ++it2;
                while (it2 != pattern_rend && (it2->isRE() || it2->isGetIterator())){
                    Arguments lmp;
                    if (it2->isGetIterator()) {
                        if (!capture_iterator(*it2, string_end, string_begin, string_end, lmp)) return false;
                    }
                    else if(!RegExpMatcher<MType>::reverse_match(it,string_begin,string_end,it2,it,filter,lmp,iteratormap))
                        return false;
                    Backend::prepend_args(lp,lmp);
                    ++it2;
                    while (it2 != pattern_rend && it2->isNone()) ++it2;
                }
                if (it2 != pattern_rend) return false;

                params = lp;
                return true;
            }

            Arguments lp;
            auto nextPosition = it;
            bool positioned = false;

            for (PIterator it2 = pattern_rbegin; it2 != pattern_rend; ){
                if( it2->isRE() ) {
                    positioned = false;
                    if(!RegExpMatcher<MType>::reverse_match(it,string_begin,string_end,it2,it,filter,lp, iteratormap))return false;
                    ++it2;
                }
                else {
                    if (!positioned) {
                        // Use the next consuming pattern's traversal for an iterator assertion.
                        auto target = it2;
                        while (target != pattern_rend && target->isGetIterator()) ++target;
                        if (target == pattern_rend) target = it2;
                        nextPosition = target->isLeftBracket()
                            ? Previous::next(it, target, string_begin, string_end, filter, iteratormap)
                            : Father::next(it, target, string_begin, string_end, filter, iteratormap);
                    }
                    if (it2->isGetIterator()) {
                        Arguments lmp;
                        if (!capture_iterator(*it2, nextPosition, string_begin, string_end, lmp)) return false;
                        Backend::prepend_args(lp, lmp);
                        positioned = true;
                        ++it2;
                        continue;
                    }

                    it = nextPosition;
                    positioned = false;
                    if (it == string_end) return false;

                    Arguments lmp;
                    if(it2->isGetModule()){ if(!process_get_module(it2,it,string_begin,string_end,lmp, filter)) return false;  }
                    else if(!module_match(*it,*it2,lmp)) return false;
                    Backend::prepend_args(lp,lmp);
                    ++it2;
                }
            }
            params = lp;
            matching_end = it;
            return true;

        }
    };

    template<template<class, class, class> class _NextElement>
    struct TreeRightMatcher
    {
        static constexpr bool linear = false;
        using PIterator = PatternIterator;
        typedef _NextElement<Iterator, PIterator, IteratorMap> NextElement;
        typedef TreeRightMatcher<_NextElement> MType;

        static bool match(Iterator matching_start,
                          Iterator  string_beg, Iterator  string_end,
                          PIterator pattern_begin, PIterator  pattern_end,
                          Iterator& last_matched, Iterator& matching_end,
                          const Filter& filter, Arguments& params,
                          IteratorMap* iteratormap = nullptr)
        {
            Iterator it = matching_start;
            PIterator it2 = pattern_begin;
            Iterator _last_matched = last_matched;

            if (pattern_begin == pattern_end) return true;
            if (it == string_end) {
                size_t d = std::distance( pattern_begin, pattern_end);
                if (d == 0) return true;
                if (d == 1 && pattern_begin->isNone()) return true;
                Arguments lp;
                while (it2 != pattern_end && (it2->isRE() || it2->isGetIterator())){
                    Arguments lmp;
                    if (it2->isGetIterator()) {
                        if (!capture_iterator(*it2, it, string_beg, string_end, lmp)) return false;
                    }
                    else if(!RegExpMatcher<MType>::match(string_end,string_beg,string_end,it2,_last_matched,it,filter,lmp,iteratormap))
                        return false;
                    Backend::append_args(lp,lmp);
                    ++it2;
                }
                if (it2 != pattern_end) return false;
                params = lp;
                return true;
            }

            Arguments lparams;

            const auto nextPattern = [&](PIterator current) {
                auto target = current;
                while (target != pattern_end && target->isGetIterator()) ++target;
                return target == pattern_end ? current : target;
            };
            if (it == _last_matched) {
                it = NextElement::next(it,nextPattern(it2),string_end, filter,iteratormap);
            }
            else {
                it = NextElement::initial_next(it, nextPattern(it2), _last_matched, string_end, filter, iteratormap);
            }
            std::stack<Iterator> bracketstack;
            bool nextpattern = true;
            bool nextsrc = true;
            while(it != string_end && it2 != pattern_end){
                nextpattern = true;
                nextsrc = true;
                if(it2->isStar()){
                    Arguments lp;
                    if(module_match(*it,*it2,lp)){
                        Backend::append_args(lparams,lp);
                    }
                    else return false;
                }
                else if(it2->isGetIterator()){
                    if (!capture_iterator(*it2, it, string_beg, string_end, lparams)) return false;
                    nextsrc = false;
                }
                else if(it2->isNone()){
                    nextsrc = false;
                }
                else if(it2->isGetModule()){
                    if(!process_get_module(it2,it,string_beg,string_end,lparams, filter))
                        return false;
                }
                else if(it2->isRE()) {
                    if(!RegExpMatcher<MType>::match(it,string_beg,string_end,it2,_last_matched,it,filter,lparams,iteratormap))
                        return false;
                    nextsrc = false;
                }
                else if(!it2->isBracket()){ // matching a pattern module

                    if(!it->isBracket()) {
                        Arguments lp; // if not a bracket, try to match
                        if(module_match(*it,*it2,lp)){
                            Backend::append_args(lparams,lp);
                        }
                        else return false;
                    }
                    else { // it->isBracket()

                        if(it->isRightBracket())return false;
                        else if(it->isLeftBracket()) {
                            it = endBracket(it,string_end,iteratormap);
                            nextpattern = false;
                        }
                    }
                }
                else { // it2->isBracket()

                    if(it2->isRightBracket()){
                        if(!it->isRightBracket()) {
                            if(it2->isExactRightBracket()) return false;
                            else {
                                bool found = false;
                                if (!bracketstack.empty()) {
                                    const auto begin = bracketstack.top();
                                    bracketstack.pop();
                                    if (iteratormap) {
                                        const auto res = iteratormap->find(iter_to_hashable(begin, string_end));
                                        if (res != iteratormap->end()) {
                                            it = res->second;
                                            found = true;
                                        }
                                    }
                                }
                                if (!found) it = endBracket(it, string_end, iteratormap, true);
                            }
                        }
                    }
                    else { // it2->isLeftBracket()
                        if(!it->isLeftBracket())return false;
                        bracketstack.push(it);
                    }
                }
                if (nextpattern) ++it2;
                if (nextsrc) {
                    _last_matched = it;
                    if(it != string_end && it2 != pattern_end)
                        it = NextElement::next(it, nextPattern(it2), string_end, filter, iteratormap);
                }
            }
            while (it2 != pattern_end && it2->isGetIterator()) {
                if (!capture_iterator(*it2, it, string_beg, string_end, lparams)) return false;
                ++it2;
            }
            if(it2 == pattern_end){
                matching_end = it;
                params = lparams;
                last_matched = _last_matched;
                return true;
            }
            else return false;
        }
    };
};

} // namespace core
