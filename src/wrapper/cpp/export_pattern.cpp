// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_cpp.h"
#include "conversions.h"
#include "cpp/matching.h"
#include <boost/python/stl_iterator.hpp>

#include "python/axialtree.h"
#undef bp

using namespace lpy_cpp_wrapper;

namespace {
using LPY(cpp::AxialTree);
using LPY(cpp::PatternArgument);
using LPY(cpp::PatternVariable);
using PatternString = PatternArgument::Subpattern;

template<class Sequence>
Sequence* make_sequence(const bp::object& modules)
{
    using Element = typename Sequence::value_type;
    auto sequence = std::make_unique<Sequence>();
    for (bp::stl_input_iterator<Element> it(modules), end; it != end; ++it)
        sequence->push_back(*it);
    return sequence.release();
}

template<class Sequence>
Sequence* make_single_module_sequence(const typename Sequence::value_type& module)
{ return new Sequence{module}; }

template<class Sequence>
struct SequenceBindings : bp::def_visitor<SequenceBindings<Sequence>> {
    using Element = typename Sequence::value_type;

    template<class Class>
    void visit(Class& cls) const {
        cls.def("__init__", bp::make_constructor(&make_sequence<Sequence>, bp::default_call_policies(), bp::arg("modules")))
            .def("__init__", bp::make_constructor(&make_single_module_sequence<Sequence>, bp::default_call_policies(), bp::arg("module")))
            .def(bp::init<const Sequence&>((bp::arg("other"))))
            .def("__len__", &Sequence::size)
            .def("__iter__", +[](const Sequence& sequence) { return python_list(sequence).attr("__iter__")(); })
            .def("__getitem__", +[](const Sequence& sequence, Py_ssize_t index) {
                return Element(sequence[checked_index(index, sequence.size())]);
            })
            .def("__setitem__", +[](Sequence& sequence, Py_ssize_t index, const Element& module) {
                sequence[checked_index(index, sequence.size())] = module;
            })
            .def("__delitem__", +[](Sequence& sequence, Py_ssize_t index) {
                sequence.erase(sequence.begin() + checked_index(index, sequence.size()));
            })
            .def("append", +[](Sequence& sequence, const Element& module) { sequence.push_back(module); });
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

    bp::class_<AxialTree>("AxialTreeCpp")
        .def(SequenceBindings<AxialTree>())
        .def("wellBracketed", &AxialTree::wellBracketed)
        .def("toAxialTree", +[](const AxialTree& source) {
            LPY(AxialTree) tree;
            tree.reserve(source.size());
            for (const auto& module : source) {
                LPY(ParamModule) converted(module.getClass(), bp::tuple());
                for (const auto& value : module.getParameterList()) converted.append(python_value(value));
                tree.append(converted);
            }
            return tree;
        }, "Convert the modules to a Python AxialTree while keeping their shared module classes.");
    bp::class_<PatternString>("PatternStringCpp")
        .def(SequenceBindings<PatternString>())
        .def("__str__", &PatternString::str)
        .def("__repr__", &PatternString::repr)
        .def("getVarNames", +[](const PatternString& pattern) { return python_list(pattern.getVarNames()); })
        .def("getVarNb", &PatternString::getVarNb)
        .def("setUnnamedVariable", &PatternString::setUnnamedVariable)
        .def("setUnnamedVariables", &PatternString::setUnnamedVariables)
        .def("getFirstClassId", +[](const PatternString& pattern) { return python_list(pattern.getFirstClassId()); })
        .def("getLastClassId", +[](const PatternString& pattern) { return python_list(pattern.getLastClassId()); });
}
