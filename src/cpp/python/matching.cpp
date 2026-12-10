/* ---------------------------------------------------------------------------
 #
 #       L-Py: L-systems in Python
 #
 #       Copyright 2003-2008 UMR Cirad/Inria/Inra Dap - Virtual Plant Team
 #
 #       File author(s): F. Boudon (frederic.boudon@cirad.fr)
 #
 # ---------------------------------------------------------------------------
 #
 #                      GNU General Public Licence
 #
 #       This program is free software; you can redistribute it and/or
 #       modify it under the terms of the GNU General Public License as
 #       published by the Free Software Foundation; either version 2 of
 #       the License, or (at your option) any later version.
 #
 #       This program is distributed in the hope that it will be useful,
 #       but WITHOUT ANY WARRANTY; without even the implied warranty of
 #       MERCHANTABILITY or FITNESS For A PARTICULAR PURPOSE. See the
 #       GNU General Public License for more details.
 #
 #       You should have received a copy of the GNU General Public
 #       License along with this program; see the file COPYING. If not,
 #       write to the Free Software Foundation, Inc., 59
 #       Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 #
 # ---------------------------------------------------------------------------
 */

#include "nativevalues.h"
#include "matching.h"
#include "../core/matching.h"
#include "argcollector_core.h"
#include "axialtree_iter.h"
#include "nodemodule.h"

namespace lpy::python {
namespace {

struct PythonMatching : ArgsCollector, core::ModuleArgumentReader<ParamModule::ParameterList> {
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

    static bp::object single_positional_pack(const Module& module, bool includeName, bool constraints) {
        if (!includeName && !constraints) return positional_values(module, 0, module.size());
        ArgList packed;
        if (includeName) append_arg(packed, name_value(module));
        for (std::size_t i = 0; i < module.size(); ++i) append_arg_ref(packed, argument_at(module, i));
        return toPyList(packed);
    }
    static bp::list positional_values(const Module& module, std::size_t first, std::size_t last) {
        bp::list result;
        for (auto index = first; index < last; ++index) result.append(argument_at(module, index));
        return result;
    }

    static bp::dict keyword_values(const Module& module, std::size_t from, bool includeName) {
        bp::dict arguments;
        if (includeName) arguments["name"] = name_value(module);
        module.forEachNamedPosition([&](const std::string& name, std::size_t i) {
            arguments[name] = argument_at(module, i);
        }, from);
        return arguments;
    }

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

using Engine = core::MatchingEngine<PythonMatching>;

} // namespace

void MatchingEngine::setModuleMatchingMethod(eModuleMatchingMethod method)
{ Engine::setModuleMatchingMethod(static_cast<Engine::eModuleMatchingMethod>(method)); }

MatchingEngine::eModuleMatchingMethod MatchingEngine::getModuleMatchingMethod()
{ return static_cast<eModuleMatchingMethod>(Engine::getModuleMatchingMethod()); }

void MatchingEngine::setStringMatchingMethod(eStringMatchingMethod method)
{ Engine::setStringMatchingMethod(static_cast<Engine::eStringMatchingMethod>(method)); }

MatchingEngine::eStringMatchingMethod MatchingEngine::getStringMatchingMethod()
{ return static_cast<eStringMatchingMethod>(Engine::getStringMatchingMethod()); }

void MatchingEngine::setInheritanceModuleMatchingActivated(bool enabled)
{ Engine::setInheritanceModuleMatchingActivated(enabled); }

bool MatchingEngine::isInheritanceModuleMatchingActivated()
{ return Engine::isInheritanceModuleMatchingActivated(); }

bool MatchingEngine::module_match(
    const core::ParamModule& module,
    const PatternModule& pattern,
    ArgList& params)
{
    return Engine::module_match(module, pattern, params);
}

bool MatchingEngine::match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& matching_end,
    core::AxialTree::const_iterator& last_matched,
    const core::ConsiderFilterPtr filter,
    ArgList& params)
{
    return Engine::match(matching_start, string_begin, string_end, pattern_begin, pattern_end, matching_end, last_matched, filter, params);
}

bool MatchingEngine::reverse_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params)
{
    return Engine::reverse_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params);
}

bool MatchingEngine::right_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& last_matched,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::right_match(matching_start, string_begin, string_end, pattern_begin, pattern_end, last_matched, matching_end, filter, params, itermap);
}

bool MatchingEngine::left_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::left_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params, itermap);
}

bool MatchingEngine::compatible_classes(
    const core::ModuleClassPtr& module,
    const core::ModuleClassPtr& pattern)
{
    return Engine::compatible_classes(module, pattern);
}

bool MatchingImplementation::simple_module_matching(
    const core::ParamModule& module,
    const PatternModule& pattern,
    ArgList& l)
{
    return Engine::module_match(module, pattern, l, Engine::eMSimple);
}

bool MatchingImplementation::module_matching_with_star(
    const core::ParamModule& module,
    const PatternModule& pattern,
    ArgList& l)
{
    return Engine::module_match(module, pattern, l, Engine::eMWithStar);
}

bool MatchingImplementation::module_matching_with_star_and_valueconstraints(
    const core::ParamModule& module,
    const PatternModule& pattern,
    ArgList& l)
{
    return Engine::module_match(module, pattern, l, Engine::eMWithStarNValueConstraint);
}

bool MatchingImplementation::string_exact_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& matching_end,
    core::AxialTree::const_iterator& last_matched,
    const core::ConsiderFilterPtr filter,
    ArgList& params)
{
    return Engine::match(matching_start, string_begin, string_end, pattern_begin, pattern_end, matching_end, last_matched, filter, params);
}

bool MatchingImplementation::string_exact_reverse_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params)
{
    return Engine::reverse_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params);
}

bool MatchingImplementation::string_right_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& last_matched,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::right_match(matching_start, string_begin, string_end, pattern_begin, pattern_end, last_matched, matching_end, filter, params, itermap, Engine::eString);
}

bool MatchingImplementation::string_left_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::left_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params, itermap, Engine::eString);
}

bool MatchingImplementation::tree_right_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_beg,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& last_matched,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::right_match(matching_start, string_beg, string_end, pattern_begin, pattern_end, last_matched, matching_end, filter, params, itermap, Engine::eAxialTree);
}

bool MatchingImplementation::tree_left_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::left_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params, itermap, Engine::eAxialTree);
}

bool MatchingImplementation::mstree_left_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::left_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params, itermap, Engine::eMScaleAxialTree);
}

bool MatchingImplementation::mltree_left_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::left_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params, itermap, Engine::eMLevelAxialTree);
}

bool MatchingImplementation::mstree_right_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_beg,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& last_matched,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::right_match(matching_start, string_beg, string_end, pattern_begin, pattern_end, last_matched, matching_end, filter, params, itermap, Engine::eMScaleAxialTree);
}

bool MatchingImplementation::mltree_right_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_beg,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& last_matched,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::right_match(matching_start, string_beg, string_end, pattern_begin, pattern_end, last_matched, matching_end, filter, params, itermap, Engine::eMLevelAxialTree);
}

} // namespace lpy::python

bool lpy::core::ArgumentConversion<lpy::python::ModuleParameterList<boost::python::object>>::toNativeValue(
    const ParamModule& module, std::size_t index, const std::type_info& type, void* output) {
    if (type != typeid(cpp::ParameterValue)) return false;
    *static_cast<cpp::ParameterValue*>(output) =
        python::interop::pattern_value(module.readArguments<python::ParamModule::ParameterList>().at(index));
    return true;
}
