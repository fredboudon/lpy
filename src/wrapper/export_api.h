// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/global.h"
#include "core/moduleclass.h"
#include <boost/python.hpp>
#include <boost/python/stl_iterator.hpp>
#include <type_traits>

namespace lpy::python::wrapper {

inline std::string filesystem_path(const boost::python::object& filename)
{
    const boost::python::object path(boost::python::handle<>(PyOS_FSPath(filename.ptr())));
    if (PyBytes_Check(path.ptr())) return boost::python::extract<std::string>(path)();
    Py_ssize_t size = 0;
    const auto* utf8 = PyUnicode_AsUTF8AndSize(path.ptr(), &size);
    if (!utf8) boost::python::throw_error_already_set();
    return std::string(utf8, size);
}

template<class System, class AlternateSystem>
struct SystemBindings : boost::python::def_visitor<SystemBindings<System, AlternateSystem>> {
    template<class Class>
    void visit(Class& cls) const {
        using Tree = typename System::String;
        using boost::python::arg;
        cls.add_property("filename", &System::getFilename, &System::setFilename)
            .add_property("derivationLength", &System::derivationLength, &System::setDerivationLength)
            .add_property("decompositionMaxDepth", &System::decompositionMaxDepth, &System::setDecompositionMaxDepth)
            .add_property("interpretationMaxDepth", &System::interpretationMaxDepth, &System::setInterpretationMaxDepth)
            .add_property("direction", +[](System& system) { return context(system).getDirection(); },
                          +[](System& system, LPY(core::eDirection) direction) { context(system).setDirection(direction); })
            .add_property("group", +[](System& system) { return context(system).getGroup(); },
                          +[](System& system, std::size_t group) { context(system).useGroup(group); })
            .def("makeCurrent", &System::makeCurrent)
            .def("isCurrent", &System::isCurrent)
            .def("isRunning", &System::isRunning, "Tell whether this L-system is executing an operation.")
            .def("done", &System::done)
            .add_property("early_return", &System::isEarlyReturnEnabled, &System::enableEarlyReturn)
            .add_property("productionThreadCount", &System::productionThreadCount, &System::setProductionThreadCount)
            .def("getShortFilename", &System::getShortFilename)
            .def("nbGroups", &System::nbGroups)
            .def("nbTotalRules", &System::nbTotalRules)
            .def("nbProductionRules", &System::nbProductionRules, boost::python::arg("group") = 0)
            .def("nbDecompositionRules", &System::nbDecompositionRules, boost::python::arg("group") = 0)
            .def("nbInterpretationRules", &System::nbInterpretationRules, boost::python::arg("group") = 0)
            .def("addRulesFrom", +[](System& system, const System& source) { system.addRulesFrom(source); },
                 arg("source"), "Copy rule groups into this L-system.")
            .def("addRulesFrom", +[](System& system, const AlternateSystem& source) { system.addRulesFrom(source); },
                 arg("source"), "Copy rule groups after checking backend compatibility.")
            .def("addSubLsystem", +[](System& system, const System& source) { system.addSubLsystem(source); },
                 arg("source"), "Copy rule groups into this L-system.")
            .def("addSubLsystem", +[](System& system, const AlternateSystem& source) { system.addSubLsystem(source); },
                 arg("source"), "Copy rule groups after checking backend compatibility.")
            .def("applyInterpretationRules", &System::applyInterpretationRules, boost::python::arg("source"),
                 "Apply interpretation rules to an AxialTree without executing turtle commands or interpretation hooks.")
            .def("applyTurtleQueries", &System::applyTurtleQueries, boost::python::arg("commands"),
                 "Execute turtle commands and write query results to the supplied AxialTree.")
            .def("renderScene", &System::renderScene, boost::python::arg("commands"),
                 "Render an AxialTree of turtle commands as a PlantGL scene without modifying the input.")
            .def("getLastComputedScene", &System::getLastComputedScene,
                 "Return the scene retained from derivation hooks, or None.")
            .def("animate", static_cast<Tree (System::*)()>(&System::animate))
            .def("animate", static_cast<Tree (System::*)(double)>(&System::animate))
            .def("animate", static_cast<Tree (System::*)(double, std::size_t)>(&System::animate))
            .def("animate", static_cast<Tree (System::*)(double, std::size_t, std::size_t)>(&System::animate))
            .def("animate", static_cast<Tree (System::*)(const Tree&, double, std::size_t, std::size_t)>(&System::animate))
            .def("record", static_cast<void (System::*)(const std::string&, const std::string&)>(&System::record),
                 (arg("prefix"), arg("suffix") = "png"))
            .def("record", static_cast<void (System::*)(const std::string&, std::size_t, const std::string&)>(&System::record),
                 (arg("prefix"), arg("nbiteration"), arg("suffix") = "png"))
            .def("record", static_cast<void (System::*)(const std::string&, std::size_t, std::size_t, const std::string&)>(&System::record),
                 (arg("prefix"), arg("begin"), arg("nbiteration"), arg("suffix") = "png"))
            .def("record", static_cast<void (System::*)(const std::string&, const Tree&, std::size_t, std::size_t,
                                                       const std::string&)>(&System::record),
                 (arg("prefix"), arg("workstring"), arg("begin"), arg("nbiteration"), arg("suffix") = "png"));
    }

private:
    static auto& context(System& system) {
        if constexpr (std::is_pointer_v<decltype(system.context())>) return *system.context();
        else return system.context();
    }
};

template<class Context, class Tree = decltype(std::declval<Context>().get_nproduction())>
struct ContextBindings : boost::python::def_visitor<ContextBindings<Context, Tree>> {
    template<class Class>
    void visit(Class& cls) const {
        using namespace boost::python;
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
            .add_property("options", make_function(+[](Context& context) -> auto& { return context.options; },
                                                   return_internal_reference<>()))
            .def("activateOptions", &Context::activateOptions)
            .add_property("animation_timestep", &Context::get_animation_timestep, &Context::set_animation_timestep)
            .def("frameDisplay", &Context::frameDisplay, (arg("enabled") = true))
            .def("isFrameDisplayed", &Context::isFrameDisplayed)
            .def("isAnimationEnabled", &Context::isAnimationEnabled)
            .def("isSelectionAlwaysRequired", &Context::isSelectionAlwaysRequired)
            .def("setSelectionAlwaysRequired", &Context::setSelectionAlwaysRequired)
            .def("requestSelection", &Context::requestSelection, (arg("message")))
            .def("isSelectionRequested", &Context::isSelectionRequested)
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
            .def("isEarlyReturnEnabled", &Context::isEarlyReturnEnabled)
            .def("current", &Context::current, return_value_policy<reference_existing_object>())
            .staticmethod("current")
            .def("currentContext", &Context::currentContext, return_value_policy<reference_existing_object>())
            .staticmethod("currentContext")
            .def("empty", &Context::empty)
            .def("declareModule", +[](Context& context, const std::string& name, const object& parameters) {
                std::vector<std::string> names;
                if (!parameters.is_none()) names.assign(stl_input_iterator<std::string>(parameters), {});
                return context.declareModule(name, names);
            }, (arg("name"), arg("parameters") = object()))
            .def("declareAlias", +[](Context& context, const std::string& alias, const LPY(core::ModuleClassPtr)& type) {
                context.declareAlias(alias, type);
            })
            .def("declareAlias", +[](Context& context, const std::string& alias, const std::string& target) {
                return context.declareAlias(alias, target);
            })
            .def("undeclareModule", +[](Context& context, const std::string& name) { context.undeclareModule(name); })
            .def("undeclareModule", +[](Context& context, const LPY(core::ModuleClassPtr)& type) {
                context.undeclareModule(type);
            })
            .def("isDeclared", +[](const Context& context, const std::string& name) { return context.isDeclared(name); })
            .def("isDeclared", +[](const Context& context, const LPY(core::ModuleClassPtr)& type) {
                return context.isDeclared(type);
            })
            .def("declaredModules", +[](const Context& context) {
                list result;
                for (const auto& module : context.declaredModules()) result.append(module);
                return result;
            })
            .def("reset_nproduction", &Context::reset_nproduction)
            .def("get_nproduction", +[](const Context& ctx) { return Tree(ctx.get_nproduction()); });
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

} // namespace lpy::python::wrapper
