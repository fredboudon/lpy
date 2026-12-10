// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "conversions.h"
#include "cpp/matching.h"
#include "../tree_arguments.h"
#include <boost/python/stl_iterator.hpp>

namespace lpy::cpp::wrapper {

struct MatchValueConverter {
    bp::object operator()(std::monostate) const { return bp::object(); }
    bp::object operator()(const LPY(cpp::PatternValue)& value) const { return python_value(value); }
    bp::object operator()(const LPY(cpp::ParamModule)& value) const { return bp::object(value); }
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

inline core::AxialTree module_string(const bp::object& object)
{
    const bp::extract<const core::AxialTree&> sequence(object);
    if (sequence.check()) return python::wrapper::withTreeArguments<ParamModule>(sequence(),
        [](const core::AxialTree& tree) { return tree; });
    const bp::extract<LPY(cpp::ParamModule)> module(object);
    if (module.check()) return {module()};
    return {iterable_items<LPY(cpp::ParamModule)>(object), bp::stl_input_iterator<LPY(cpp::ParamModule)>()};
}

inline core::AxialTree::const_iterator starting_at(const core::AxialTree& source, Py_ssize_t index)
{
    if (source.empty() && index == -1) return source.end();
    return source.begin() + checked_index(index, source.size(), true);
}

} // namespace lpy::cpp::wrapper
