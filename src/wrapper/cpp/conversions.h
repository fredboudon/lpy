// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "cpp/patternmodule.h"
#include "python/nativevalues.h"
#include <boost/python.hpp>

namespace lpy::cpp::wrapper {
namespace bp = boost::python;

using python::interop::pattern_value;
using python::interop::python_error;
using python::interop::python_field;
using python::interop::python_value;

inline std::size_t checked_index(Py_ssize_t index, std::size_t size, bool allowEnd = false)
{
    const auto length = static_cast<Py_ssize_t>(size);
    if (index < 0) index += length;
    if (index < 0 || index > length || (!allowEnd && index == length))
        python_error(PyExc_IndexError, "index out of range");
    return static_cast<std::size_t>(index);
}

inline LPY(cpp::ParameterValue) native_value(const bp::object& object, LPY(cpp::ParameterValue)*)
{ return pattern_value(object); }
inline LPY(cpp::PatternArgument) native_value(const bp::object& object, LPY(cpp::PatternArgument)*)
{ return bp::extract<LPY(cpp::PatternArgument)>(object); }

inline bp::object value_to_python(const LPY(cpp::ParameterValue)& value) { return python_value(value); }
inline bp::object value_to_python(const LPY(cpp::PatternArgument)& value) { return bp::object(value); }

template<class Range>
bp::list python_list(const Range& range)
{
    bp::list result;
    for (const auto& value : range) result.append(value);
    return result;
}

} // namespace lpy::cpp::wrapper
