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

#include "export_api.h"
#include <plantgl/python/boost_python.h>

namespace lpy::python::wrapper {


template <class T>
boost::python::list py_getslice(T * module, boost::python::slice sl) {
    int beg = 0;
    if (sl.start() != boost::python::object()) beg = boost::python::extract<int>(sl.start())();
    int end = module->size();
    if (sl.stop() != boost::python::object()) end = boost::python::extract<int>(sl.stop())();
    return module->getSliceItemAt(beg, end);

}

template <class T>
void py_delslice(T * module, boost::python::slice sl) {
    int beg = 0;
    if (sl.start() != boost::python::object()) beg = boost::python::extract<int>(sl.start())();
    int end = module->size();
    if (sl.stop() != boost::python::object()) end = boost::python::extract<int>(sl.stop())();
    return module->delSliceItemAt(beg, end);

}

template<class Module, class Stored = Module>
class module_func : public boost::python::def_visitor<module_func<Module, Stored>> {
    friend class boost::python::def_visitor_access;
    using Parameter = typename Module::ParameterType;

    // Tree elements are core values. Borrow their argument block for reads and
    // publish the updated block after a write. Pattern modules are already typed.
    static decltype(auto) read(const Stored& stored) {
        if constexpr (std::is_same_v<Module, Stored>) return (stored);
        else return Module(stored);
    }
    template<class Edit>
    static void edit(Stored& stored, Edit operation) {
        if constexpr (std::is_same_v<Module, Stored>) operation(stored);
        else {
            Module module(stored);
            operation(module);
            stored = module;
        }
    }

    template<class Class>
    void visit(Class& c) const {
        c.def("__tuple__", +[](const Stored& m) { return read(m).toTuple(); })
         .def("__getitem__", +[](const Stored& m, int i) { return read(m).getItemAt(i); })
         .def("__getitem__", +[](const Stored& m, boost::python::slice s) {
             const auto& module = read(m);
             return py_getslice(&module, s);
         })
         .def("__setitem__", +[](Stored& m, int i, const Parameter& v) {
             edit(m, [&](Module& module) { module.setItemAt(i, v); });
         })
         .def("__delitem__", +[](Stored& m, int i) {
             edit(m, [&](Module& module) { module.delItemAt(i); });
         })
         .def("__delitem__", +[](Stored& m, boost::python::slice s) {
             edit(m, [&](Module& module) { py_delslice(&module, s); });
         })
         .def("append", +[](Stored& m, const Parameter& v) { edit(m, [&](Module& module) { module.append(v); }); })
         .def("prepend", +[](Stored& m, const Parameter& v) { edit(m, [&](Module& module) { module.prepend(v); }); })
         .def(boost::python::self == boost::python::self)
         .def(boost::python::self != boost::python::self)
         .add_property("args", +[](const Stored& m) { return read(m).getPyArgs(); },
             +[](Stored& m, const boost::python::list& args) { edit(m, [&](Module& module) { module.setPyArgs(args); }); })
         .def("getParameterNames", &Stored::getParameterNames)
         .def(ParameterMetadataBindings<Stored>())
         .def("getParameter", +[](const Stored& m, const std::string& name) { return read(m).getParameter(name); })
         .def("setParameter", +[](Stored& m, const std::string& name, const Parameter& v) {
             edit(m, [&](Module& module) { module.setParameter(name, v); });
         })
         .def("getNamedParameters", +[](const Stored& m, boost::python::dict& args, size_t from) {
             read(m).getNamedParameters(args, from);
         }, (boost::python::arg("receiver"), boost::python::arg("fromIndex") = 0));
    }
};

} // namespace lpy::python::wrapper
