// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "conversions.h"
#include "cpp/matching.h"
#include <boost/python/stl_iterator.hpp>

namespace lpy_cpp_wrapper {

struct MatchValueConverter {
    bp::object operator()(std::monostate) const { return bp::object(); }
    bp::object operator()(const LPY(cpp::PatternValue)& value) const { return python_value(value); }
    bp::object operator()(const LPY(cpp::MatchModule)& value) const { return bp::object(value); }
    bp::object operator()(const LPY(cpp::IteratorCapture)& value) const { return bp::object(value); }
    bp::object operator()(const LPY(cpp::MatchValue)::List& values) const {
        bp::list result;
        for (const auto& value : values) result.append(std::visit(*this, value.value));
        return result;
    }
    bp::object operator()(const LPY(cpp::MatchValue)::Keywords& values) const {
        bp::dict result;
        for (const auto& [name, value] : values) result[name] = std::visit(*this, value.value);
        return result;
    }
};

template<class Value>
bp::stl_input_iterator<Value> iterable_items(const bp::object& object)
{
    const bp::object iterator(bp::handle<>(PyObject_GetIter(object.ptr())));
    return bp::stl_input_iterator<Value>(iterator);
}

inline LPY(cpp::ModuleString) module_string(const bp::object& object)
{
    const bp::extract<const LPY(cpp::ModuleString)&> sequence(object);
    if (sequence.check()) return sequence();
    const bp::extract<const LPY(cpp::MatchModule)&> module(object);
    if (module.check()) return {module()};
    return {iterable_items<LPY(cpp::MatchModule)>(object), bp::stl_input_iterator<LPY(cpp::MatchModule)>()};
}

inline LPY(cpp::ModuleString)::const_iterator starting_at(const LPY(cpp::ModuleString)& source, Py_ssize_t index)
{
    if (source.empty() && index == -1) return source.end();
    return source.begin() + checked_index(index, source.size(), true);
}

} // namespace lpy_cpp_wrapper
