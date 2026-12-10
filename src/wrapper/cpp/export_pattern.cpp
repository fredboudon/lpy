// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_cpp.h"
#include "conversions.h"
#include "cpp/matching.h"
#include "axialtree.h"
#include <boost/python/stl_iterator.hpp>

#include "python/module.h"
#include "../export_lstring.h"

namespace lpy::cpp::wrapper {
#undef bp

using namespace lpy::cpp::wrapper;

namespace {
using LPY(cpp::PatternArgument);
using LPY(cpp::PatternVariable);
using NativePatternString = PatternArgument::Subpattern;

template<class Sequence>
using SequenceModule = std::conditional_t<std::is_same_v<Sequence, AxialTreeCpp>, ParamModule, typename Sequence::value_type>;

template<class Sequence>
Sequence* make_sequence(const bp::object& modules)
{
    using Element = SequenceModule<Sequence>;
    auto sequence = std::make_unique<Sequence>();
    for (bp::stl_input_iterator<Element> it(modules), end; it != end; ++it)
        sequence->push_back(*it);
    return sequence.release();
}

template<class Sequence>
Sequence* make_single_module_sequence(const SequenceModule<Sequence>& module)
{ return new Sequence{module}; }

template<class Sequence>
struct SequenceConstructors : bp::def_visitor<SequenceConstructors<Sequence>> {
    template<class Class>
    void visit(Class& cls) const {
        cls.def("__init__", bp::make_constructor(&make_sequence<Sequence>, bp::default_call_policies(), bp::arg("modules")))
            .def("__init__", bp::make_constructor(&make_single_module_sequence<Sequence>, bp::default_call_policies(), bp::arg("module")))
            .def(bp::init<const Sequence&>((bp::arg("other"))))
            .def("__iter__", +[](const Sequence& sequence) { bp::list modules;
                for (const auto& module : sequence) modules.append(SequenceModule<Sequence>(module));
                return modules.attr("__iter__")(); });
    }
};

} // namespace

void export_cpp_patterns()
{
    bp::class_<PatternVariable>("PatternVariableCpp", bp::init<bp::optional<std::string>>())
        .add_property("name", bp::make_function(&PatternVariable::name, bp::return_value_policy<bp::copy_const_reference>()),
                      &PatternVariable::setName)
        .def("varname", &PatternVariable::varname)
        .def("isNamed", &PatternVariable::isNamed)
        .def("isArgs", &PatternVariable::isArgs)
        .def("isKwds", &PatternVariable::isKwds)
        .def("setUnnamed", &PatternVariable::setUnnamed)
        .def(bp::self == bp::self);

    bp::class_<PatternArgument>("PatternArgumentCpp", bp::no_init)
        .def("capture", &PatternArgument::capture).staticmethod("capture")
        .def("literal", +[](const bp::object& value) { return PatternArgument::literal(pattern_value(value)); })
        .staticmethod("literal")
        .def("subpattern", &PatternArgument::subpattern).staticmethod("subpattern")
        .def("moduleClass", &PatternArgument::moduleClass).staticmethod("moduleClass")
        .def("getCapture", +[](const PatternArgument& argument) {
            const auto* capture = argument.getCapture();
            return capture ? bp::object(*capture) : bp::object();
        })
        .def("getValue", +[](const PatternArgument& argument) {
            const auto* value = argument.getValue();
            return value ? python_value(*value) : bp::object();
        })
        .def("getSubpattern", +[](const PatternArgument& argument) {
            const auto* pattern = argument.getSubpattern();
            return pattern ? bp::object(*pattern) : bp::object();
        })
        .def("getModuleClass", &PatternArgument::getModuleClass)
        .def("isNamed", &PatternArgument::isNamed)
        .def("varname", &PatternArgument::varname)
        .def("setUnnamed", &PatternArgument::setUnnamed)
        .def(bp::self == bp::self);

    bp::class_<AxialTreeCpp>("AxialTreeCpp")
        .def(SequenceConstructors<AxialTreeCpp>())
        .def(lpy::python::wrapper::lstring_func<AxialTreeCpp, false, ParamModule>())
        .def(lpy::python::wrapper::TreeSearchBindings<AxialTreeCpp, ParamModule, PatternModule>())
        .def("toAxialTree", +[](const AxialTreeCpp& source) {
            core::AxialTree tree;
            tree.reserve(source.size());
            for (const auto& module : source) {
                lpy::python::ParamModule converted(module.getClass(), bp::tuple());
                for (const auto& value : module.readArguments<ParamModule::ParameterList>()) converted.append(python_value(value));
                tree.append(converted);
            }
            return tree;
        }, "Convert the modules to an AxialTreePython while keeping their shared module classes.");
    bp::class_<NativePatternString>("PatternStringCpp")
        .def(SequenceConstructors<NativePatternString>())
        .def(lpy::python::wrapper::lstring_func<NativePatternString, false>())
        .def("__str__", &NativePatternString::str)
        .def("__repr__", &NativePatternString::repr)
        .def("getVarNames", +[](const NativePatternString& pattern) { return python_list(pattern.getVarNames()); })
        .def("getVarNb", &NativePatternString::getVarNb)
        .def("setUnnamedVariable", &NativePatternString::setUnnamedVariable)
        .def("setUnnamedVariables", &NativePatternString::setUnnamedVariables)
        .def("getFirstClassId", +[](const NativePatternString& pattern) { return python_list(pattern.getFirstClassId()); })
        .def("getLastClassId", +[](const NativePatternString& pattern) { return python_list(pattern.getLastClassId()); });
}

} // namespace lpy::cpp::wrapper
