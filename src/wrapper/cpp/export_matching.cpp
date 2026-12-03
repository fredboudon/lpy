// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_cpp.h"
#include "conversions.h"
#include "cpp/matching.h"

using namespace lpy_cpp_wrapper;

namespace {
using LPY(cpp::IteratorCapture);
using LPY(cpp::MatchArguments);
using LPY(cpp::MatchModule);
using LPY(cpp::MatchValue);
using LPY(cpp::MatchingEngine);
using LPY(cpp::ModuleFilter);
using LPY(cpp::ModuleString);
using LPY(cpp::PatternArgument);
using LPY(cpp::PatternModule);
using LPY(cpp::PatternValue);
using PatternString = PatternArgument::Subpattern;

struct MatchValueConverter {
    bp::object operator()(std::monostate) const { return bp::object(); }
    bp::object operator()(const PatternValue& value) const { return python_value(value); }
    bp::object operator()(const MatchModule& value) const { return bp::object(value); }
    bp::object operator()(const IteratorCapture& value) const { return bp::object(value); }
    bp::object operator()(const MatchValue::List& values) const {
        bp::list result;
        for (const auto& value : values) result.append(std::visit(*this, value.value));
        return result;
    }
    bp::object operator()(const MatchValue::Keywords& values) const {
        bp::dict result;
        for (const auto& [name, value] : values) result[name] = std::visit(*this, value.value);
        return result;
    }
};

struct PythonModuleFilter : ModuleFilter, bp::wrapper<ModuleFilter> {
    bool isIgnored(const LPY(core::Module)& module) const override {
        if (const auto override = get_override("isIgnored")) return override(LPY(core::Module)(module));
        python_error(PyExc_NotImplementedError, "override ModuleFilterCpp.isIgnored");
        return false;
    }
};

bp::object match_module(const MatchModule& module, const PatternModule& pattern)
{
    MatchArguments captures;
    if (!MatchingEngine::module_match(module, pattern, captures)) return bp::object();
    return MatchValueConverter{}(captures);
}

ModuleString::const_iterator starting_at(const ModuleString& source, Py_ssize_t index)
{
    if (source.empty() && index == -1) return source.end();
    return source.begin() + checked_index(index, source.size(), true);
}

bp::object match_forward(const ModuleString& source, const PatternString& pattern, Py_ssize_t index)
{
    const auto start = starting_at(source, index);
    auto next = start;
    auto matched = start;
    MatchArguments captures;
    if (!MatchingEngine::match(start, source.begin(), source.end(), pattern.begin(), pattern.end(),
                               next, matched, nullptr, captures)) return bp::object();
    return MatchValueConverter{}(captures);
}

bp::object match_reverse(const ModuleString& source, const PatternString& pattern, Py_ssize_t index)
{
    const auto start = starting_at(source, index);
    auto next = start;
    MatchArguments captures;
    if (!MatchingEngine::reverse_match(start, source.begin(), source.end(), pattern.rbegin(), pattern.rend(),
                                       next, nullptr, captures)) return bp::object();
    return MatchValueConverter{}(captures);
}

// Own the sequences during callbacks so Python filters can mutate the caller's copies safely.
template<bool Right>
bp::object match_context(ModuleString source, PatternString pattern, Py_ssize_t index, const bp::object& filter)
{
    const auto start = starting_at(source, index);
    const ModuleFilter* nativeFilter = filter.is_none() ? nullptr : bp::extract<const ModuleFilter*>(filter)();
    auto next = start;
    MatchingEngine::IteratorMap map;
    MatchArguments captures;
    if constexpr (Right) {
        auto matched = start;
        if (!MatchingEngine::right_match(start, source.cbegin(), source.cend(), pattern.cbegin(), pattern.cend(),
                                         matched, next, nativeFilter, captures, &map)) return bp::object();
    } else {
        if (!MatchingEngine::left_match(start, source.cbegin(), source.cend(), pattern.crbegin(), pattern.crend(),
                                        next, nativeFilter, captures, &map)) return bp::object();
    }
    return MatchValueConverter{}(captures);
}
} // namespace

void export_cpp_matching()
{
    bp::class_<IteratorCapture>("IteratorCaptureCpp", bp::no_init)
        .def_readonly("position", &IteratorCapture::position);
    bp::class_<PythonModuleFilter, boost::noncopyable>("ModuleFilterCpp")
        .def("isIgnored", bp::pure_virtual(&ModuleFilter::isIgnored));

    bp::enum_<MatchingEngine::eModuleMatchingMethod>("ModuleMatchingMethodCpp")
        .value("eMSimple", MatchingEngine::eMSimple)
        .value("eMWithStar", MatchingEngine::eMWithStar)
        .value("eMWithStarNValueConstraint", MatchingEngine::eMWithStarNValueConstraint);
    bp::enum_<MatchingEngine::eStringMatchingMethod>("StringMatchingMethodCpp")
        .value("eString", MatchingEngine::eString)
        .value("eAxialTree", MatchingEngine::eAxialTree)
        .value("eMLevelAxialTree", MatchingEngine::eMLevelAxialTree)
        .value("eMScaleAxialTree", MatchingEngine::eMScaleAxialTree);

    bp::class_<MatchingEngine>("MatchingEngineCpp", bp::no_init)
        .def("module_match", match_module, (bp::arg("module"), bp::arg("pattern")), "Return captures, or None if the module does not match.")
        .staticmethod("module_match")
        .def("match", match_forward, (bp::arg("source"), bp::arg("pattern"), bp::arg("start") = 0), "Match forward and return captures, or None.")
        .staticmethod("match")
        .def("reverse_match", match_reverse, (bp::arg("source"), bp::arg("pattern"), bp::arg("start") = -1))
        .staticmethod("reverse_match")
        .def("left_match", match_context<false>, (bp::arg("source"), bp::arg("pattern"), bp::arg("start"), bp::arg("filter") = bp::object()))
        .staticmethod("left_match")
        .def("right_match", match_context<true>, (bp::arg("source"), bp::arg("pattern"), bp::arg("start"), bp::arg("filter") = bp::object()))
        .staticmethod("right_match")
        .def("compatible_classes", &MatchingEngine::compatible_classes).staticmethod("compatible_classes")
        .def("getModuleMatchingMethod", &MatchingEngine::getModuleMatchingMethod).staticmethod("getModuleMatchingMethod")
        .def("setModuleMatchingMethod", &MatchingEngine::setModuleMatchingMethod).staticmethod("setModuleMatchingMethod")
        .def("getStringMatchingMethod", &MatchingEngine::getStringMatchingMethod).staticmethod("getStringMatchingMethod")
        .def("setStringMatchingMethod", &MatchingEngine::setStringMatchingMethod).staticmethod("setStringMatchingMethod")
        .def("isInheritanceModuleMatchingActivated", &MatchingEngine::isInheritanceModuleMatchingActivated)
        .staticmethod("isInheritanceModuleMatchingActivated")
        .def("setInheritanceModuleMatchingActivated", &MatchingEngine::setInheritanceModuleMatchingActivated)
        .staticmethod("setInheritanceModuleMatchingActivated");
}
