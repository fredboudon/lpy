// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/global.h"
#include <boost/python.hpp>
#include <type_traits>

namespace lpy_wrapper {

template<class System>
struct SystemBindings : boost::python::def_visitor<SystemBindings<System>> {
    template<class Class>
    void visit(Class& cls) const {
        cls.add_property("filename", &System::getFilename, &System::setFilename)
            .add_property("derivationLength", &System::derivationLength, &System::setDerivationLength)
            .add_property("decompositionMaxDepth", &System::decompositionMaxDepth, &System::setDecompositionMaxDepth)
            .add_property("interpretationMaxDepth", &System::interpretationMaxDepth, &System::setInterpretationMaxDepth)
            .add_property("direction", +[](System& system) { return context(system).getDirection(); },
                          +[](System& system, LPY(eDirection) direction) { context(system).setDirection(direction); })
            .add_property("group", +[](System& system) { return context(system).getGroup(); },
                          +[](System& system, std::size_t group) { context(system).useGroup(group); })
            .def("getShortFilename", &System::getShortFilename)
            .def("nbGroups", &System::nbGroups)
            .def("nbTotalRules", &System::nbTotalRules)
            .def("nbProductionRules", &System::nbProductionRules, boost::python::arg("group") = 0)
            .def("nbDecompositionRules", &System::nbDecompositionRules, boost::python::arg("group") = 0)
            .def("nbInterpretationRules", &System::nbInterpretationRules, boost::python::arg("group") = 0);
    }

private:
    static auto& context(System& system) {
        if constexpr (std::is_pointer_v<decltype(system.context())>) return *system.context();
        else return system.context();
    }
};

template<class Context>
struct ContextBindings : boost::python::def_visitor<ContextBindings<Context>> {
    template<class Class>
    void visit(Class& cls) const {
        using boost::python::object;
        cls.def("makeCurrent", &Context::makeCurrent)
            .def("isCurrent", &Context::isCurrent)
            .def("done", &Context::done)
            .def("__enter__", +[](Context& context) -> Context& {
                context.makeCurrent();
                return context;
            }, boost::python::return_internal_reference<>())
            .def("__exit__", +[](Context& context, const object&, const object&, const object&) {
                context.done();
                return false;
            })
            .add_property("direction", &Context::getDirection, &Context::setDirection)
            .add_property("group", &Context::getGroup, &Context::useGroup)
            .add_property("returnIfNoMatching", +[](const Context& context) { return context.return_if_no_matching; },
                          &Context::setReturnIfNoMatching)
            .add_property("bracketMappingOptimLevel", &Context::brackectMappingOptimLevel,
                          &Context::setBracketMappingOptimLevel)
            .add_property("axiomDecompositionEnabled", &Context::axiomDecompositionEnabled,
                          &Context::enableAxiomDecomposition)
            .def("forward", &Context::forward)
            .def("backward", &Context::backward)
            .def("isForward", &Context::isForward)
            .def("useGroup", &Context::useGroup)
            .def("getGroup", &Context::getGroup)
            .def("getIterationNb", &Context::getIterationNb)
            .def("stop", &Context::stop)
            .def("isEarlyReturnEnabled", &Context::isEarlyReturnEnabled);
    }
};

template<class Rule>
struct RuleBindings : boost::python::def_visitor<RuleBindings<Rule>> {
    template<class Class>
    void visit(Class& cls) const {
        cls.add_property("id", &Rule::getId, &Rule::setId)
            .add_property("groupId", &Rule::getGroupId, &Rule::setGroupId)
            .def("name", &Rule::name)
            .def("nbParameters", &Rule::nbParameters)
            .def("nbContexts", &Rule::nbContexts)
            .def("isContextFree", &Rule::isContextFree)
            .def("hasQuery", &Rule::hasQuery)
            .def("forwardCompatible", &Rule::forwardCompatible)
            .def("backwardCompatible", &Rule::backwardCompatible);
    }
};

template<class Module>
struct ParameterMetadataBindings : boost::python::def_visitor<ParameterMetadataBindings<Module>> {
    template<class Class>
    void visit(Class& cls) const {
        cls.def("argSize", &Module::size)
            .def("empty", &Module::empty)
            .def("hasArg", &Module::hasArg)
            .def("__len__", &Module::size)
            .def("getParameterPosition", &Module::getParameterPosition)
            .def("getNamedParameterNb", &Module::getNamedParameterNb)
            .def("hasParameter", &Module::hasParameter);
    }
};

} // namespace lpy_wrapper
