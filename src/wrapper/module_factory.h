// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/moduleclass.h"
#include <boost/python.hpp>
#include <boost/python/raw_function.hpp>

namespace lpy::python::wrapper {

template<class System, class Factory>
auto moduleFactory(Factory create) {
    namespace py = boost::python;
    return py::raw_function([create](py::tuple args, py::dict kwargs) -> py::object {
        if (py::len(kwargs) != 0 || py::len(args) < 2) {
            PyErr_SetString(PyExc_TypeError, "makeModule(name, *values) requires a module name and positional values");
            py::throw_error_already_set();
        }
        py::object identity = args[1];
        py::extract<const core::ModuleClass&> type(identity);
        const std::string name = type.check() ? type().name : py::extract<std::string>(identity)();
        py::tuple values(py::handle<>(PyTuple_GetSlice(args.ptr(), 2, py::len(args))));
        return py::object(create(py::extract<System&>(args[0])(), name, values));
    }, 2);
}

} // namespace lpy::python::wrapper
