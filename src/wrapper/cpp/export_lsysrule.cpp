// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_cpp.h"
#include "matching_conversions.h"
#include "cpp/lsysrule.h"

using namespace lpy_cpp_wrapper;

namespace {
using LPY(cpp::LsysRule);
using LPY(cpp::MatchArguments);
using LPY(cpp::MatchModule);
using LPY(cpp::MatchValue);
using LPY(cpp::ModuleFilter);
using LPY(cpp::ModuleString);
using LPY(cpp::PatternModule);
using LPY(cpp::IteratorCapture);
using PatternString = LsysRule::Pattern;

PatternString pattern_string(const bp::object& object)
{
    if (object.is_none()) return {};
    const bp::extract<const PatternString&> sequence(object);
    if (sequence.check()) return sequence();
    const bp::extract<const PatternModule&> module(object);
    if (module.check()) return {module()};
    return {iterable_items<PatternModule>(object), bp::stl_input_iterator<PatternModule>()};
}

MatchValue from_capture(const bp::object& object);

struct CaptureRecursion {
    CaptureRecursion() {
        if (Py_EnterRecursiveCall(" while converting a C++ capture")) bp::throw_error_already_set();
    }
    ~CaptureRecursion() { Py_LeaveRecursiveCall(); }
};

MatchArguments from_captures(const bp::object& objects)
{
    MatchArguments captures;
    for (auto it = iterable_items<bp::object>(objects), end = bp::stl_input_iterator<bp::object>(); it != end; ++it)
        captures.push_back(from_capture(*it));
    return captures;
}

MatchValue from_capture(const bp::object& object)
{
    const CaptureRecursion recursion;
    if (object.is_none()) return {};
    if (PyList_Check(object.ptr()) || PyTuple_Check(object.ptr())) return {from_captures(object)};
    if (PyDict_Check(object.ptr())) {
        MatchValue::Keywords captures;
        bp::dict mapping = bp::extract<bp::dict>(object);
        const auto keys = mapping.keys();
        for (bp::stl_input_iterator<bp::object> it(keys), end; it != end; ++it)
            captures.emplace(bp::extract<std::string>(*it)(), from_capture(mapping[*it]));
        return {std::move(captures)};
    }
    const bp::extract<const MatchModule&> module(object);
    if (module.check()) return {module()};
    const bp::extract<const IteratorCapture&> iterator(object);
    if (iterator.check()) return {iterator()};
    return {pattern_value(object)};
}

void consider(LsysRule& rule, const bp::object& filter)
{
    if (filter.is_none()) {
        rule.consider(nullptr);
        return;
    }
    auto* native = bp::extract<const ModuleFilter*>(filter)();
    auto owner = std::make_shared<bp::object>(filter);
    rule.consider(std::shared_ptr<const ModuleFilter>(owner, native));
}

LsysRule* make_rule(const bp::object& predecessor, const bp::object& body, const bp::object& left,
                    const bp::object& right, const bp::object& newLeft, const bp::object& newRight,
                    std::size_t id, std::size_t group, char prefix)
{
    if (!PyCallable_Check(body.ptr())) python_error(PyExc_TypeError, "body must be callable");
    LsysRule::Patterns patterns;
    patterns.predecessor = pattern_string(predecessor);
    patterns.left = pattern_string(left);
    patterns.right = pattern_string(right);
    patterns.newLeft = pattern_string(newLeft);
    patterns.newRight = pattern_string(newRight);
    return new LsysRule(std::move(patterns), [body](const MatchArguments& captures) -> std::optional<ModuleString> {
        const bp::object result = body(MatchValueConverter{}(captures));
        if (result.is_none()) return std::nullopt;
        return module_string(result);
    }, id, group, prefix);
}

bp::object apply(const LsysRule& rule, const bp::object& captures)
{
    bool applied = false;
    auto production = captures.is_none() ? rule.apply(&applied) : rule.apply(from_captures(captures), &applied);
    return applied ? bp::object(production) : bp::object();
}

// Own the inspected strings until the rule and any attached filter finish using their iterators.
template<LPY(eDirection) Direction>
bp::object match(const LsysRule& rule, const bp::object& source, Py_ssize_t index, const bp::object& destination)
{
    const auto input = module_string(source);
    const auto output = destination.is_none() ? ModuleString{} : module_string(destination);
    const auto start = starting_at(input, index);
    auto next = start;
    MatchArguments captures;
    if (!rule.match(input, start, output, next, captures, nullptr, Direction)) return bp::object();
    return bp::make_tuple(std::distance(input.begin(), next), MatchValueConverter{}(captures));
}

} // namespace

void export_cpp_lsysrule()
{
    bp::class_<LsysRule>("LsysRuleCpp", bp::no_init)
        .def("__init__", bp::make_constructor(make_rule, bp::default_call_policies(),
            (bp::arg("predecessor"), bp::arg("body"), bp::arg("left") = bp::object(),
             bp::arg("right") = bp::object(), bp::arg("new_left") = bp::object(), bp::arg("new_right") = bp::object(),
             bp::arg("id") = 0, bp::arg("group") = 0, bp::arg("prefix") = 'p')),
             "Build a native rule. body(captures) returns modules, or None to decline the rule.")
        .def(bp::init<const LsysRule&>())
        .add_property("id", &LsysRule::getId, &LsysRule::setId)
        .add_property("groupId", &LsysRule::getGroupId, &LsysRule::setGroupId)
        .def("name", &LsysRule::name)
        .def("__str__", &LsysRule::name)
        .def("nbParameters", &LsysRule::nbParameters)
        .def("nbContexts", &LsysRule::nbContexts)
        .def("isContextFree", &LsysRule::isContextFree)
        .def("hasQuery", &LsysRule::hasQuery)
        .def("forwardCompatible", &LsysRule::forwardCompatible)
        .def("backwardCompatible", &LsysRule::backwardCompatible)
        .def("consider", consider, bp::arg("filter"))
        .def("parameterNames", +[](const LsysRule& rule) { return python_list(rule.formalParameters()); })
        .def("predecessor", &LsysRule::predecessor, bp::return_value_policy<bp::copy_const_reference>())
        .def("leftContext", &LsysRule::leftContext, bp::return_value_policy<bp::copy_const_reference>())
        .def("rightContext", &LsysRule::rightContext, bp::return_value_policy<bp::copy_const_reference>())
        .def("newLeftContext", &LsysRule::newLeftContext, bp::return_value_policy<bp::copy_const_reference>())
        .def("newRightContext", &LsysRule::newRightContext, bp::return_value_policy<bp::copy_const_reference>())
        .def("match", match<LPY(eForward)>, (bp::arg("source"), bp::arg("start") = 0, bp::arg("destination") = bp::object()),
             "Return (next index, captures), or None if the rule does not match.")
        .def("reverse_match", match<LPY(eBackward)>, (bp::arg("source"), bp::arg("start") = -1,
                                                    bp::arg("destination") = bp::object()))
        .def("apply", apply, (bp::arg("captures") = bp::object()))
        .def("__call__", apply, (bp::arg("captures") = bp::object()))
        .def("applyTo", +[](const LsysRule& rule, ModuleString& destination, const bp::object& captures, LPY(eDirection) direction) {
            return rule.applyTo(destination, from_captures(captures), nullptr, direction);
        }, (bp::arg("destination"), bp::arg("captures"), bp::arg("direction") = LPY(eForward)))
        .def("process", +[](const LsysRule& rule, const bp::object& source, LPY(eDirection) direction) {
            return rule.process(module_string(source), direction);
        }, (bp::arg("source"), bp::arg("direction") = LPY(eForward)));
}
