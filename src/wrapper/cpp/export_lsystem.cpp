// SPDX-License-Identifier: GPL-2.0-or-later
#include "export_cpp.h"
#include "matching_conversions.h"
#include "cpp/lsystem.h"

using namespace lpy_cpp_wrapper;

namespace {
using LPY(cpp::Lsystem);
using LPY(cpp::LsysRule);
using LPY(cpp::LsysContext);
using LPY(cpp::AxialTree);

std::string filesystem_path(const bp::object& filename)
{
    const bp::object path(bp::handle<>(PyOS_FSPath(filename.ptr())));
    if (PyBytes_Check(path.ptr())) return bp::extract<std::string>(path)();
    Py_ssize_t size = 0;
    const auto* utf8 = PyUnicode_AsUTF8AndSize(path.ptr(), &size);
    if (!utf8) bp::throw_error_already_set();
    return std::string(utf8, size);
}

Lsystem* load_lsystem(const bp::object& filename)
{ return new Lsystem(filesystem_path(filename)); }

AxialTree axiom(const Lsystem& system) { return system.getAxiom(); }

void set_axiom(Lsystem& system, const bp::object& modules)
{ system.setAxiom(module_string(modules)); }

AxialTree derive_source(Lsystem& system, const bp::object& source, const bp::object& iterations)
{
    const auto count = iterations.is_none() ? system.derivationLength() : bp::extract<std::size_t>(iterations)();
    return system.derive(module_string(source), count);
}

AxialTree simulate(Lsystem& system, const bp::object& iterations)
{
    const auto count = iterations.is_none() ? system.derivationLength() : bp::extract<std::size_t>(iterations)();
    return system.interpret(system.derive(count));
}

template<Lsystem::eRuleType Type>
LsysRule rule_at(const Lsystem& system, Py_ssize_t position, Py_ssize_t group)
{
    const auto groupIndex = checked_index(group, system.nbGroups());
    const auto index = checked_index(position, system.nbRules(Type, groupIndex));
    if constexpr (Type == Lsystem::eProduction) return system.productionRule(index, groupIndex);
    if constexpr (Type == Lsystem::eDecomposition) return system.decompositionRule(index, groupIndex);
    return system.interpretationRule(index, groupIndex);
}

} // namespace

void export_cpp_lsystem()
{
    auto system = bp::class_<Lsystem, boost::noncopyable>("LsystemCpp");
    system.def("__init__", bp::make_constructor(load_lsystem, bp::default_call_policies(), bp::arg("filename")))
        .def("read", +[](Lsystem& system, const bp::object& filename) { system.read(filesystem_path(filename)); },
             bp::arg("filename"))
        .add_property("axiom", axiom, set_axiom)
        .add_property("filename", &Lsystem::getFilename, &Lsystem::setFilename)
        .add_property("derivationLength", &Lsystem::derivationLength, &Lsystem::setDerivationLength)
        .add_property("decompositionMaxDepth", &Lsystem::decompositionMaxDepth, &Lsystem::setDecompositionMaxDepth)
        .add_property("interpretationMaxDepth", &Lsystem::interpretationMaxDepth, &Lsystem::setInterpretationMaxDepth)
        .add_property("direction", &Lsystem::getDirection, &Lsystem::setDirection)
        .add_property("group", &Lsystem::getGroup, &Lsystem::setGroup)
        .def("getShortFilename", &Lsystem::getShortFilename)
        .def("context", static_cast<LsysContext& (Lsystem::*)()>(&Lsystem::context), bp::return_internal_reference<>())
        .def("addRule", &Lsystem::addRule, (bp::arg("rule"), bp::arg("type") = Lsystem::eProduction, bp::arg("group") = 0))
        .def("addProductionRule", &Lsystem::addProductionRule, (bp::arg("rule"), bp::arg("group") = 0))
        .def("addDecompositionRule", &Lsystem::addDecompositionRule, (bp::arg("rule"), bp::arg("group") = 0))
        .def("addInterpretationRule", &Lsystem::addInterpretationRule, (bp::arg("rule"), bp::arg("group") = 0))
        .def("addSubLsystem", &Lsystem::addSubLsystem)
        .def("nbGroups", &Lsystem::nbGroups)
        .def("nbTotalRules", &Lsystem::nbTotalRules)
        .def("nbProductionRules", &Lsystem::nbProductionRules, (bp::arg("group") = 0))
        .def("nbDecompositionRules", &Lsystem::nbDecompositionRules, (bp::arg("group") = 0))
        .def("nbInterpretationRules", &Lsystem::nbInterpretationRules, (bp::arg("group") = 0))
        .def("productionRule", rule_at<Lsystem::eProduction>, (bp::arg("index") = 0, bp::arg("group") = 0))
        .def("decompositionRule", rule_at<Lsystem::eDecomposition>, (bp::arg("index") = 0, bp::arg("group") = 0))
        .def("interpretationRule", rule_at<Lsystem::eInterpretation>, (bp::arg("index") = 0, bp::arg("group") = 0))
        .def("empty", &Lsystem::empty)
        .def("clear", &Lsystem::clear)
        .def("derive", derive_source, (bp::arg("source"), bp::arg("iterations") = bp::object()))
        .def("derive", static_cast<AxialTree (Lsystem::*)(std::size_t)>(&Lsystem::derive), bp::arg("iterations"))
        .def("derive", static_cast<AxialTree (Lsystem::*)()>(&Lsystem::derive))
        .def("simulate", simulate, (bp::arg("iterations") = bp::object()),
             "Derive the axiom and return its final interpretation as an AxialTreeCpp.")
        .def("interpret", +[](const Lsystem& system, const bp::object& source) {
            return system.interpret(module_string(source));
        }, bp::arg("source"))
        .def("sceneInterpretation", +[](const Lsystem& system, const bp::object& source) {
            return system.sceneInterpretation(module_string(source));
        }, bp::arg("source"), "Interpret a C++ module string directly as a PlantGL scene.")
        .def("decompose", +[](const Lsystem& system, const bp::object& source) {
            return system.decompose(module_string(source));
        }, bp::arg("source"))
        .def("partial_derivation", +[](const Lsystem& system, const bp::object& source, std::size_t offset, std::size_t length) {
            return system.partial_derivation(module_string(source), offset, length);
        }, (bp::arg("source"), bp::arg("offset"), bp::arg("length")));
    system.attr("iterate") = system.attr("derive");
}
