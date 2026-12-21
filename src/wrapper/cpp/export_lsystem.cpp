// SPDX-License-Identifier: GPL-2.0-or-later
#include "../export_api.h"
#include "../module_factory.h"
#include "export_cpp.h"
#include "matching_conversions.h"
#include "cpp/compilation.h"
#include "cpp/lsystem.h"
#include "python/lsystem.h"

namespace lpy::cpp::wrapper {

using namespace lpy::cpp::wrapper;

namespace {
using LPY(cpp::Lsystem);
using LPY(cpp::LsysRule);
using LPY(cpp::LsysContext);

using lpy::python::wrapper::filesystem_path;

std::string runtime_parameter_text(PyObject* value)
{
    Py_ssize_t size = 0;
    const auto* text = PyUnicode_AsUTF8AndSize(value, &size);
    if (!text) bp::throw_error_already_set();
    return std::string(text, static_cast<std::size_t>(size));
}

std::string runtime_parameter_name(PyObject* name)
{
    if (!PyUnicode_Check(name)) python_error(PyExc_TypeError, "runtime parameter names must be strings");
    return runtime_parameter_text(name);
}

core::RuntimeParameterValue native_runtime_parameter(PyObject* value)
{
    if (PyBool_Check(value)) return value == Py_True;
    if (PyLong_Check(value)) {
        int overflow = 0;
        const auto integer = PyLong_AsLongLongAndOverflow(value, &overflow);
        if (PyErr_Occurred()) bp::throw_error_already_set();
        if (overflow == 0) return static_cast<std::int64_t>(integer);
        if (overflow > 0) {
            const auto unsignedInteger = PyLong_AsUnsignedLongLong(value);
            if (PyErr_Occurred()) bp::throw_error_already_set();
            return static_cast<std::uint64_t>(unsignedInteger);
        }
        python_error(PyExc_OverflowError, "runtime parameter integer is too small for a signed 64-bit value");
    }
    if (PyFloat_Check(value)) return PyFloat_AS_DOUBLE(value);
    if (PyUnicode_Check(value)) return runtime_parameter_text(value);
    if (value == Py_None) return core::RuntimeGraphic{};
    // Both concrete Python constructors and exported SceneObjectPtr snapshots
    // expose the base class reference, but use different smart-pointer holders.
    const bp::extract<PGL::SceneObject&> graphic(value);
    if (graphic.check()) return core::RuntimeGraphic{GraphicKind::None, &graphic()};
    python_error(PyExc_TypeError, "runtime parameter values must be bool, int, float, str, PlantGL objects or None");
    return false;
}

core::RuntimeParameterValues native_runtime_parameters(const bp::object& values)
{
    if (!PyDict_Check(values.ptr())) python_error(PyExc_TypeError, "runtime parameter overrides must be a dict");

    core::RuntimeParameterValues result;
    Py_ssize_t position = 0;
    PyObject* name;
    PyObject* value;
    while (PyDict_Next(values.ptr(), &position, &name, &value)) {
        auto parameterName = runtime_parameter_name(name);
        result.emplace(std::move(parameterName), native_runtime_parameter(value));
    }
    return result;
}

bp::object runtime_parameter_string(const std::string& value)
{
    return bp::object(bp::handle<>(PyUnicode_FromStringAndSize(value.data(), static_cast<Py_ssize_t>(value.size()))));
}

bp::object python_runtime_parameter(const core::RuntimeParameterValue& value)
{
    return std::visit([](const auto& scalar) -> bp::object {
        if constexpr (std::is_same_v<std::decay_t<decltype(scalar)>, std::string>)
            return runtime_parameter_string(scalar);
        else if constexpr (std::is_same_v<std::decay_t<decltype(scalar)>, core::RuntimeGraphic>)
            return scalar.object ? bp::object(scalar.object) : bp::object();
        else
            return bp::object(scalar);
    }, value);
}

const char* runtime_parameter_type(const core::RuntimeParameterValue& value)
{
    return std::visit([](const auto& scalar) {
        using Type = std::decay_t<decltype(scalar)>;
        if constexpr (std::is_same_v<Type, bool>) return "boolean";
        else if constexpr (std::is_same_v<Type, std::int64_t>) return "signed";
        else if constexpr (std::is_same_v<Type, std::uint64_t>) return "unsigned";
        else if constexpr (std::is_same_v<Type, double>) return "real";
        else if constexpr (std::is_same_v<Type, core::RuntimeGraphic>) {
            switch (scalar.kind) {
            case GraphicKind::Appearance: return "appearance";
            case GraphicKind::Curve2D: return "curve2d";
            case GraphicKind::Function: return "function";
            case GraphicKind::Geometry: return "geometry";
            default: throw std::logic_error("Unknown graphical runtime parameter");
            }
        }
        else return "text";
    }, value);
}

bp::dict runtime_parameters(const Lsystem& system)
{
    bp::dict result;
    for (const auto& parameter : system.runtimeParameters()) {
        bp::dict description;
        description["type"] = runtime_parameter_type(parameter.defaultValue);
        description["default"] = python_runtime_parameter(parameter.defaultValue);
        description["value"] = python_runtime_parameter(parameter.value);
        result[runtime_parameter_string(parameter.name)] = description;
    }
    return result;
}

bp::dict runtime_parameter_values(const Lsystem& system)
{
    bp::dict result;
    for (const auto& [name, value] : system.runtimeParameterValues())
        result[runtime_parameter_string(name)] = python_runtime_parameter(value);
    return result;
}

// Reacquire the GIL before Boost.Python translates either a result or an exception.
struct ReleasedGIL {
    PyThreadState* thread = PyEval_SaveThread();
    ~ReleasedGIL() { PyEval_RestoreThread(thread); }
};

core::AxialTree axiom(const Lsystem& system) { return system.getAxiom(); }

void set_axiom(Lsystem& system, const bp::object& modules)
{ system.setAxiom(module_string(modules)); }

core::AxialTree derive_source(Lsystem& system, const bp::object& source, const bp::object& iterations)
{
    const auto count = iterations.is_none() ? system.derivationLength() : bp::extract<std::size_t>(iterations)();
    return system.derive(module_string(source), count);
}

core::AxialTree simulate(Lsystem& system, const bp::object& iterations)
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
    bp::class_<Compilation, boost::noncopyable>("CppCompilation",
            bp::init<std::string, std::string>((bp::arg("source"), bp::arg("filename"))))
        .def("compile", +[](Compilation& job) {
            ReleasedGIL release;
            job.compile();
        }, "Prepare a native model once, without the GIL or loading the library.")
        .def("cancel", &Compilation::cancel, "Request cancellation without waiting for the worker.")
        .def("canTrackDependencies", &Compilation::canTrackDependencies)
        .def("isCurrent", +[](const Compilation& job) {
            return job.isCurrent();
        })
        .def("isCurrent", +[](const Compilation& job, const Compilation& candidate) {
            ReleasedGIL release;
            return job.isCurrent(candidate);
        }, bp::arg("candidate"), "Check compiler and header inputs for the same source and path.")
        .def("load", +[](Compilation& job, const bp::object& overrides) {
            return job.load(overrides.is_none() ? core::RuntimeParameterValues{} : native_runtime_parameters(overrides)).release();
        },
             bp::return_value_policy<bp::manage_new_object>(),
             bp::arg("overrides") = bp::object(),
             "Load an independent copy of the prepared library with optional runtime parameter overrides.");

    auto system = bp::class_<Lsystem, boost::noncopyable>("LsystemCpp");
    system.def("makeModule", lpy::python::wrapper::moduleFactory<Lsystem>([](Lsystem& system, const std::string& name, const bp::tuple& args) {
            std::vector<ParameterValue> values;
            for (bp::stl_input_iterator<bp::object> it(args), end; it != end; ++it) values.push_back(pattern_value(*it));
            return system.makeModule(name, values);
        }))
        .def("read", +[](Lsystem& system, const bp::object& filename) { system.read(filesystem_path(filename)); },
             bp::arg("filename"))
        .def("setCode", &Lsystem::setCode, bp::arg("code"), "Load and compile an L-system from source code.")
        .def("runtimeParameters", runtime_parameters, "Return each runtime parameter's type, default and current value.")
        .def("runtimeParameterValues", runtime_parameter_values, "Return the current runtime parameter values.")
        .def("runtimeParameter", +[](const Lsystem& system, const bp::object& name) {
            return python_runtime_parameter(system.runtimeParameter(runtime_parameter_name(name.ptr())));
        }, bp::arg("name"))
        .def("setRuntimeParameter", +[](Lsystem& system, const bp::object& name, const bp::object& value) {
            const auto parameterName = runtime_parameter_name(name.ptr());
            system.setRuntimeParameter(parameterName, native_runtime_parameter(value.ptr()));
        }, (bp::arg("name"), bp::arg("value")))
        .def("setRuntimeParameters", +[](Lsystem& system, const bp::object& values) {
            system.setRuntimeParameters(native_runtime_parameters(values));
        }, bp::arg("values"))
        .add_property("axiom", axiom, set_axiom)
        .def(lpy::python::wrapper::SystemBindings<Lsystem, lpy::python::Lsystem>())
        .def("context", static_cast<LsysContext& (Lsystem::*)()>(&Lsystem::context), bp::return_internal_reference<>())
        .def("addRule", static_cast<void (Lsystem::*)(const LsysRule&, Lsystem::eRuleType, std::size_t)>(&Lsystem::addRule),
             (bp::arg("rule"), bp::arg("type") = Lsystem::eProduction, bp::arg("group") = 0))
        .def("addRule", +[](Lsystem& system, const lpy::python::LsysRule& rule, Lsystem::eRuleType type, std::size_t group) {
            system.addRule(rule, type, group);
        }, (bp::arg("rule"), bp::arg("type") = Lsystem::eProduction, bp::arg("group") = 0))
        .def("addProductionRule", &Lsystem::addProductionRule, (bp::arg("rule"), bp::arg("group") = 0))
        .def("addDecompositionRule", &Lsystem::addDecompositionRule, (bp::arg("rule"), bp::arg("group") = 0))
        .def("addInterpretationRule", &Lsystem::addInterpretationRule, (bp::arg("rule"), bp::arg("group") = 0))
        .def("setProductionRuleParallelizable", &Lsystem::setProductionRuleParallelizable,
             (bp::arg("index"), bp::arg("group") = 0, bp::arg("enabled") = true))
        .def("productionRule", rule_at<Lsystem::eProduction>, (bp::arg("index") = 0, bp::arg("group") = 0))
        .def("decompositionRule", rule_at<Lsystem::eDecomposition>, (bp::arg("index") = 0, bp::arg("group") = 0))
        .def("interpretationRule", rule_at<Lsystem::eInterpretation>, (bp::arg("index") = 0, bp::arg("group") = 0))
        .def("empty", &Lsystem::empty)
        .def("clear", &Lsystem::clear)
        .def("derive", derive_source, (bp::arg("source"), bp::arg("iterations") = bp::object()))
        .def("derive", +[](Lsystem& system, const bp::object& source, std::size_t start, std::size_t count,
                             bool previouslyInterpreted) {
            return system.derive(module_string(source), start, count, previouslyInterpreted);
        }, (bp::arg("workstring"), bp::arg("starting_iter"), bp::arg("nb_iter"),
            bp::arg("previouslyinterpreted") = false))
        .def("derive", +[](Lsystem& s, std::size_t n) { return s.derive(n); }, bp::arg("iterations"))
        .def("derive", +[](Lsystem& s) { return s.derive(); })
        .def("simulate", simulate, (bp::arg("iterations") = bp::object()),
             "Derive the axiom and return its final interpretation as an AxialTree.")
        .def("interpret", +[](const Lsystem& system, const bp::object& source) {
            bp::extract<core::AxialTree&> tree(source);
            if (tree.check()) return system.interpret(tree());
            return system.interpret(module_string<core::ParamModule>(source));
        }, bp::arg("source"))
        .def("sceneInterpretation", +[](const Lsystem& system, const bp::object& source) {
            return system.sceneInterpretation(module_string<core::ParamModule>(source));
        }, bp::arg("source"), "Interpret a module string directly as a PlantGL scene.")
        .def("plot", +[](const Lsystem& system, const bp::object& source, bool checkLastComputedScene) {
            system.plot(module_string<core::ParamModule>(source), checkLastComputedScene);
        }, (bp::arg("source"), bp::arg("checkLastComputedScene") = false))
        .def("_prepareAnimationFrame", +[](Lsystem& system, const core::AxialTree& source, const bp::object& step) {
            std::optional<std::size_t> index;
            if (!step.is_none()) index = bp::extract<std::size_t>(step)();
            auto frame = system.prepareAnimationFrame(source, index);
            return bp::make_tuple(frame.tree, frame.scene, frame.stopped);
        }, (bp::arg("source"), bp::arg("step") = bp::object()))
        .def("decompose", +[](const Lsystem& system, const bp::object& source) {
            return system.decompose(module_string(source));
        }, bp::arg("source"))
        .def("partial_derivation", +[](const Lsystem& system, const bp::object& source, std::size_t offset, std::size_t length) {
            return system.partial_derivation(module_string(source), offset, length);
        }, (bp::arg("source"), bp::arg("offset"), bp::arg("length")));
    system.attr("iterate") = system.attr("derive");
}

} // namespace lpy::cpp::wrapper
