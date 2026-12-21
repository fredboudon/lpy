// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "cpp/nativearguments.h"
#include "cpp/runtime_graphic.h"
#include <boost/python.hpp>
#include <plantgl/math/util_vector.h>

namespace lpy::python::interop {
namespace bp = boost::python;

inline void python_error(PyObject* type, const char* message)
{
    PyErr_SetString(type, message);
    bp::throw_error_already_set();
}

inline cpp::ParameterValue pattern_value(const bp::object& object)
{
    auto* value = object.ptr();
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
        python_error(PyExc_OverflowError, "integer is too small for a signed 64-bit C++ value");
    }
    if (PyFloat_Check(value)) return PyFloat_AS_DOUBLE(value);
    if (PyUnicode_Check(value)) {
        Py_ssize_t size = 0;
        const auto* text = PyUnicode_AsUTF8AndSize(value, &size);
        if (!text) bp::throw_error_already_set();
        return std::string(text, static_cast<std::size_t>(size));
    }
    const bp::extract<TOOLS(Vector3)> vector(object);
    if (vector.check()) {
        const auto coordinates = vector();
        return cpp::detail::makeTurtleVector({coordinates.x(), coordinates.y(), coordinates.z()});
    }
    python_error(PyExc_TypeError, "expected a bool, int, float, str or Vector3 for a C++ value");
    return false;
}

inline bp::object python_object(const cpp::detail::ObjectView* object)
{
    if (object && object->graphic)
        return bp::object(cpp::detail::RuntimeGraphicData::get(*object).object->deepcopy());
    if (object && object->isTurtleVector()) {
        const auto& vector = *static_cast<const cpp::detail::TurtleVector*>(object->value);
        return bp::object(TOOLS(Vector3)(vector[0], vector[1], vector[2]));
    }
    python_error(PyExc_TypeError, "a model-defined C++ object has no Python conversion");
    return {};
}

inline bp::object python_value(const cpp::ParameterValue& value)
{
    return std::visit([](const auto& scalar) -> bp::object {
        if constexpr (std::is_same_v<std::decay_t<decltype(scalar)>, LPY(cpp::detail::ObjectValue)>) {
            return python_object(scalar.view());
        } else {
            return bp::object(scalar);
        }
    }, value);
}

inline bp::object python_field(const core::ParamModule& module, std::size_t index)
{
    const auto value = module.readArguments<cpp::NativeArguments>().field(index).scalar;
    switch (value.kind) {
    case cpp::detail::ScalarKind::Boolean: return bp::object(value.boolean);
    case cpp::detail::ScalarKind::Signed: return bp::object(value.signedInteger);
    case cpp::detail::ScalarKind::Unsigned: return bp::object(value.unsignedInteger);
    case cpp::detail::ScalarKind::Real: return bp::object(value.real);
    case cpp::detail::ScalarKind::Text: return bp::object(std::string(value.text, value.textSize));
    case cpp::detail::ScalarKind::Object:
        return python_object(value.object);
    }
    return {};
}

} // namespace lpy::python::interop
