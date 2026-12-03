// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "cpp/patternmodule.h"
#include <boost/python.hpp>

namespace lpy_cpp_wrapper {
namespace bp = boost::python;

inline void python_error(PyObject* type, const char* message)
{
    PyErr_SetString(type, message);
    bp::throw_error_already_set();
}

inline std::size_t checked_index(Py_ssize_t index, std::size_t size, bool allowEnd = false)
{
    const auto length = static_cast<Py_ssize_t>(size);
    if (index < 0) index += length;
    if (index < 0 || index > length || (!allowEnd && index == length))
        python_error(PyExc_IndexError, "index out of range");
    return static_cast<std::size_t>(index);
}

inline LPY(cpp::PatternValue) pattern_value(const bp::object& object)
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
    python_error(PyExc_TypeError, "expected a bool, int, float or str for a C++ value");
    return false;
}

inline bp::object python_value(const LPY(cpp::PatternValue)& value)
{
    return std::visit([](const auto& scalar) { return bp::object(scalar); }, value);
}

inline double native_value(const bp::object& object, double*) { return bp::extract<double>(object); }
inline LPY(cpp::PatternValue) native_value(const bp::object& object, LPY(cpp::PatternValue)*)
{ return pattern_value(object); }
inline LPY(cpp::PatternArgument) native_value(const bp::object& object, LPY(cpp::PatternArgument)*)
{ return bp::extract<LPY(cpp::PatternArgument)>(object); }

inline bp::object value_to_python(double value) { return bp::object(value); }
inline bp::object value_to_python(const LPY(cpp::PatternValue)& value) { return python_value(value); }
inline bp::object value_to_python(const LPY(cpp::PatternArgument)& value) { return bp::object(value); }

template<class Range>
bp::list python_list(const Range& range)
{
    bp::list result;
    for (const auto& value : range) result.append(value);
    return result;
}

} // namespace lpy_cpp_wrapper
