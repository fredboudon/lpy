/* ---------------------------------------------------------------------------
 #
 #       L-Py: L-systems in Python
 #
 #       Copyright 2003-2008 UMR Cirad/Inria/Inra Dap - Virtual Plant Team
 #
 #       File author(s): F. Boudon (frederic.boudon@cirad.fr)
 #
 # ---------------------------------------------------------------------------
 #
 #                      GNU General Public Licence
 #
 #       This program is free software; you can redistribute it and/or
 #       modify it under the terms of the GNU General Public License as
 #       published by the Free Software Foundation; either version 2 of
 #       the License, or (at your option) any later version.
 #
 #       This program is distributed in the hope that it will be useful,
 #       but WITHOUT ANY WARRANTY; without even the implied warranty of
 #       MERCHANTABILITY or FITNESS For A PARTICULAR PURPOSE. See the
 #       GNU General Public License for more details.
 #
 #       You should have received a copy of the GNU General Public
 #       License along with this program; see the file COPYING. If not,
 #       write to the Free Software Foundation, Inc., 59
 #       Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 #
 # ---------------------------------------------------------------------------
 */

#include "python/consider.h"
#include <boost/python.hpp>
#include <boost/python/stl_iterator.hpp>

namespace lpy::python::wrapper {

namespace bp = boost::python;

namespace {

using core::Module;
using core::ModuleClassPtr;
using core::ModuleFilter;

struct PythonModuleFilter : ModuleFilter, bp::wrapper<ModuleFilter> {
    bool isIgnored(const Module& module) const override {
        if (const auto implementation = get_override("isIgnored")) return implementation(Module(module));
        PyErr_SetString(PyExc_NotImplementedError, "override ModuleFilter.isIgnored");
        bp::throw_error_already_set();
        return false;
    }
};

ConsiderFilterPtr make_filter(const bp::object& modules, eConsiderMethod method)
{
    const bp::extract<std::string> text(modules);
    if (text.check()) return std::make_shared<ConsiderFilter>(LPY(python::resolveFilterModules)(text()), method);
    using Iterator = bp::stl_input_iterator<ModuleClassPtr>;
    return std::make_shared<ConsiderFilter>(core::ModuleClassList(Iterator(modules), Iterator{}), method);
}

template<eConsiderMethod Method>
ConsiderFilterPtr make_named_filter(const bp::object& modules)
{
    const bp::extract<std::string> text(modules);
    if (text.check() ? text().empty() : bp::len(modules) == 0) return {};
    return make_filter(modules, Method);
}

} // namespace

void export_Consider()
{
    bp::enum_<eConsiderMethod>("eConsiderMethod")
        .value("eConsider", eConsider)
        .value("eIgnore", eIgnore)
        .export_values();

    bp::class_<PythonModuleFilter, boost::noncopyable>("ModuleFilter")
        .def("isIgnored", bp::pure_virtual(&ModuleFilter::isIgnored));
    bp::scope().attr("ModuleFilterCpp") = bp::scope().attr("ModuleFilter");

    bp::class_<ConsiderFilter, ConsiderFilterPtr, bp::bases<ModuleFilter>, boost::noncopyable>(
        "ConsiderFilter", "Filter the modules to consider in a rule context.", bp::no_init)
        .def("__init__", bp::make_constructor(make_filter, bp::default_call_policies(),
            (bp::arg("modules"), bp::arg("method") = eConsider)))
        .def("isIgnored", static_cast<bool (ConsiderFilter::*)(const std::string&) const>(&ConsiderFilter::isIgnored))
        .def("isIgnored", static_cast<bool (ConsiderFilter::*)(const Module&) const>(&ConsiderFilter::isIgnored))
        .def("isIgnored", static_cast<bool (ConsiderFilter::*)(const ModuleClassPtr&) const>(&ConsiderFilter::isIgnored))
        .def("isConsidered", static_cast<bool (ConsiderFilter::*)(const std::string&) const>(&ConsiderFilter::isConsidered))
        .def("isConsidered", static_cast<bool (ConsiderFilter::*)(const Module&) const>(&ConsiderFilter::isConsidered))
        .def("isConsidered", static_cast<bool (ConsiderFilter::*)(const ModuleClassPtr&) const>(&ConsiderFilter::isConsidered))
        .def("ignoring", &ConsiderFilter::ignoring)
        .def("keyword", &ConsiderFilter::keyword)
        .def("str", &ConsiderFilter::str)
        .def("consider", make_named_filter<eConsider>).staticmethod("consider")
        .def("ignore", make_named_filter<eIgnore>).staticmethod("ignore")
        .def("ignorePredefined", &ConsiderFilter::ignorePredefined).staticmethod("ignorePredefined");
}

} // namespace lpy::python::wrapper
