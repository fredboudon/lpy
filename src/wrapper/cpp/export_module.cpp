// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_cpp.h"
#include "conversions.h"
#include "cpp/matching.h"
#include <boost/python/stl_iterator.hpp>

using namespace lpy_cpp_wrapper;

namespace {

template<class Module, class Identity>
Module* make_module(Identity identity, const bp::object& values)
{
    using Parameter = typename Module::ParameterType;
    auto module = std::make_unique<Module>(std::move(identity));
    for (bp::stl_input_iterator<bp::object> it(values), end; it != end; ++it)
        module->append(native_value(*it, static_cast<Parameter*>(nullptr)));
    return module.release();
}

template<class Module>
struct ModuleBindings : bp::def_visitor<ModuleBindings<Module>> {
    using Parameter = typename Module::ParameterType;
    using ModuleClassPtr = LPY(core::ModuleClassPtr);

    static Parameter convert(const bp::object& value) {
        return native_value(value, static_cast<Parameter*>(nullptr));
    }
    static bp::list arguments(const Module& module) {
        bp::list values;
        for (const auto& value : module.getParameterList()) values.append(value_to_python(value));
        return values;
    }
    static bp::list parameter_names(const Module& module) {
        return python_list(module.getParameterNames());
    }
    static bp::dict named_parameters(const Module& module, std::size_t from) {
        bp::dict values;
        module.forEachNamedParameter([&](const std::string& name, const Parameter& value) {
            values[name] = value_to_python(value);
        }, from);
        return values;
    }

    template<class Class>
    void visit(Class& cls) const {
        cls.def(bp::init<ModuleClassPtr>((bp::arg("module_class"))))
            .def(bp::init<const Module&>((bp::arg("other"))))
            .def("__init__", bp::make_constructor(&make_module<Module, std::string>, bp::default_call_policies(),
                                                  (bp::arg("name"), bp::arg("args"))))
            .def("__init__", bp::make_constructor(&make_module<Module, ModuleClassPtr>, bp::default_call_policies(),
                                                  (bp::arg("module_class"), bp::arg("args"))))
            .def("__len__", &Module::size)
            .def("__iter__", +[](const Module& module) { return arguments(module).attr("__iter__")(); })
            .def("__getitem__", +[](const Module& module, Py_ssize_t index) {
                return value_to_python(module.getAt(checked_index(index, module.size())));
            })
            .def("__setitem__", +[](Module& module, Py_ssize_t index, const bp::object& value) {
                module.setAt(checked_index(index, module.size()), convert(value));
            })
            .def("__delitem__", +[](Module& module, Py_ssize_t index) {
                module.delAt(checked_index(index, module.size()));
            })
            .def("append", +[](Module& module, const bp::object& value) { module.append(convert(value)); })
            .def("prepend", +[](Module& module, const bp::object& value) { module.prepend(convert(value)); })
            .add_property("args", arguments)
            .def("getParameterNames", parameter_names)
            .def("getParameterPosition", &Module::getParameterPosition)
            .def("getNamedParameterNb", &Module::getNamedParameterNb)
            .def("hasParameter", &Module::hasParameter)
            .def("getParameter", +[](const Module& module, const std::string& name) {
                return value_to_python(module.getParameter(name));
            })
            .def("setParameter", +[](Module& module, const std::string& name, const bp::object& value) {
                module.setParameter(name, convert(value));
            })
            .def("getNamedParameters", named_parameters, (bp::arg("fromIndex") = 0))
            .def(bp::self == bp::self)
            .def(bp::self != bp::self);
    }
};

LPY(cpp::MatchModule)* make_match_module(const LPY(cpp::ParamModule)& source)
{
    auto module = std::make_unique<LPY(cpp::MatchModule)>(source.getClass());
    for (auto value : source.getParameterList()) module->append(value);
    return module.release();
}

} // namespace

void export_cpp_modules()
{
    using LPY(core::Module);
    using LPY(cpp::ParamModule);
    using LPY(cpp::MatchModule);
    using LPY(cpp::PatternModule);

    bp::class_<ParamModule, bp::bases<Module>>("ParamModuleCpp", bp::init<const std::string&>())
        .def(ModuleBindings<ParamModule>());
    bp::class_<MatchModule, bp::bases<Module>>("MatchModuleCpp", bp::init<const std::string&>())
        .def(ModuleBindings<MatchModule>())
        .def("__init__", bp::make_constructor(make_match_module));
    bp::class_<PatternModule, bp::bases<Module>>("PatternModuleCpp", bp::init<const std::string&>())
        .def(ModuleBindings<PatternModule>())
        .def("getVarNames", +[](const PatternModule& pattern) { return python_list(pattern.getVarNames()); })
        .def("getVarNb", &PatternModule::getVarNb)
        .def("setUnnamedVariable", &PatternModule::setUnnamedVariable)
        .def("setUnnamedVariables", &PatternModule::setUnnamedVariables)
        .def("getFirstClassId", +[](const PatternModule& pattern) { return python_list(pattern.getFirstClassId()); })
        .def("getLastClassId", +[](const PatternModule& pattern) { return python_list(pattern.getLastClassId()); });
}
