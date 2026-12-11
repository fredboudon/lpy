// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "nativevalues.h"
#include "../core/matching.h"
#include "argcollector_core.h"
#include "axialtree_iter.h"
#include "nodemodule.h"
#include "patternstring.h"

namespace lpy::python::detail {

struct MatchingBackend : ArgsCollector, core::ModuleArgumentReader<ParamModule::ParameterList> {
    using PatternModule = lpy::python::PatternModule;
    using PatternString = lpy::python::PatternString;
    using Iterator = core::AxialTree::const_iterator;
    using IteratorMap = core::AxialTree::IteratorMap;
    using Filter = core::ConsiderFilterPtr;
    using Arguments = ArgList;

    // A foreign field can produce a temporary Python object. Captures own it.
    static void append_arg_ref(Arguments& captures, const bp::object& value) { append_arg(captures, value); }

    static bp::object argument_at(const Module& module, std::size_t index) {
        if (module.hasArgumentLayout<ParameterList>()) return arguments(module).at(index);
        return interop::python_field(module, index);
    }

    static bool is_args(const LsysVar& variable) { return variable.isArgs(); }
    static bool is_kwargs(const LsysVar& variable) { return variable.isKwds(); }
    static bool ignores_value(const LsysVar& variable) { return !variable.isNamed() && !variable.hasCondition(); }
    static bool has_condition(const LsysVar& variable) { return variable.hasCondition(); }
    static bool is_compatible(const LsysVar& variable, const bp::object& value) {
        return variable.isCompatible(value);
    }

    static bp::object name_value(const Module& module) { return bp::object(module.name()); }
    static bp::list empty_list() { return bp::list(); }
    static bp::object missing_value() { return bp::object(); }

    static bp::object pack_positional(Arguments&& values, bool singleCapture) {
        // A sole positional pack in the constrained or wildcard forms has
        // historically exposed ArgList with the default Python collector.
        if (singleCapture) return toPyList(values);
        bp::list result;
        const auto count = len(values);
        for (std::size_t index = 0; index < count; ++index) result.append(values[index]);
        return result;
    }

    static bp::dict make_keyword_pack() { return {}; }
    static void set_keyword(bp::dict& pack, const std::string& name, const bp::object& value) {
        pack[name] = value;
    }

    static std::size_t capture_count(const Arguments& captures) { return len(captures); }
    static bp::object capture_at(const Arguments& captures, std::size_t index) { return captures[index]; }

    static const PatternString& subpattern(const LsysVar& variable) {
        return bp::extract<const PatternString&>(variable.getPyValue())();
    }
    static std::size_t repetition_bound(const LsysVar& variable) {
        return bp::extract<std::size_t>(variable.getPyValue())();
    }
    static core::ModuleClassPtr captured_class(const LsysVar& variable) {
        return bp::extract<core::ModuleClassPtr>(variable.getPyValue())();
    }

    static bp::object module_value(Iterator it, Iterator begin, Iterator end, const Filter& filter) {
        return bp::object(NodeModule(it, begin, end, filter));
    }
    static bp::object iterator_value(Iterator it, Iterator, Iterator end) {
        return bp::object(PyAxialTreeIterator(it, end));
    }
};

using PythonMatching = MatchingBackend;
using PythonMatchingEngine = core::MatchingEngine<MatchingBackend>;

} // namespace lpy::python::detail
