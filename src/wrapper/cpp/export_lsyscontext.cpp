// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_cpp.h"
#include "matching_conversions.h"
#include "cpp/lsyscontext.h"

using namespace lpy_cpp_wrapper;

namespace {
using LPY(cpp::LsysContext);
using LPY(core::ModuleClassPtr);

ModuleClassPtr declare(LsysContext& context, const std::string& name, const bp::object& parameters)
{
    std::vector<std::string> names;
    if (!parameters.is_none()) names.assign(iterable_items<std::string>(parameters), {});
    return context.declare(name, names);
}

LsysContext& enter(LsysContext& context)
{
    context.makeCurrent();
    return context;
}

bool exit_context(LsysContext& context, const bp::object&, const bp::object&, const bp::object&)
{
    context.done();
    return false;
}
} // namespace

void export_cpp_lsyscontext()
{
    bp::class_<LsysContext, boost::noncopyable>("LsysContextCpp")
        .def("makeCurrent", &LsysContext::makeCurrent)
        .def("isCurrent", &LsysContext::isCurrent)
        .def("done", &LsysContext::done)
        .def("__enter__", enter, bp::return_internal_reference<>())
        .def("__exit__", exit_context)
        .def("current", &LsysContext::current, bp::return_value_policy<bp::reference_existing_object>(),
             "Return the active C++ context as a borrowed reference, or None.")
        .staticmethod("current")
        .def("clear", &LsysContext::clear)
        .add_property("direction", &LsysContext::getDirection, &LsysContext::setDirection)
        .add_property("group", &LsysContext::getGroup, &LsysContext::useGroup)
        .add_property("returnIfNoMatching", bp::make_getter(&LsysContext::return_if_no_matching),
                      &LsysContext::setReturnIfNoMatching)
        .add_property("bracketMappingOptimLevel", &LsysContext::brackectMappingOptimLevel,
                      &LsysContext::setBracketMappingOptimLevel)
        .add_property("axiomDecompositionEnabled", &LsysContext::axiomDecompositionEnabled,
                      &LsysContext::enableAxiomDecomposition)
        .def("forward", &LsysContext::forward)
        .def("backward", &LsysContext::backward)
        .def("isForward", &LsysContext::isForward)
        .def("useGroup", &LsysContext::useGroup)
        .def("getGroup", &LsysContext::getGroup)
        .def("getIterationNb", &LsysContext::getIterationNb)
        .def("stop", &LsysContext::stop)
        .def("isEarlyReturnEnabled", &LsysContext::isEarlyReturnEnabled)
        .def("declare", declare, (bp::arg("name"), bp::arg("parameters") = bp::object()))
        .def("declareAlias", &LsysContext::declareAlias)
        .def("isDeclared", &LsysContext::isDeclared)
        .def("declaredModules", +[](const LsysContext& context) { return python_list(context.declaredModules()); })
        .def("nproduce", +[](LsysContext& context, const bp::object& production) {
            context.nproduce(module_string(production));
        })
        .def("reset_nproduction", &LsysContext::reset_nproduction)
        .def("get_nproduction", &LsysContext::get_nproduction)
        .def("set_nproduction", +[](LsysContext& context, const bp::object& production) {
            context.set_nproduction(module_string(production));
        });

    bp::def("nproduceCpp", +[](const bp::object& production) { LPY(cpp::nproduce)(module_string(production)); },
            "Append modules to the active C++ rule's production.");
}
