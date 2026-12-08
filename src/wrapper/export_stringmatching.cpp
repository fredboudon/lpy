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

#include "core/stringmatching.h"
#include <boost/python.hpp>

namespace lpy::python::wrapper {
using namespace boost::python;


object values(core::StringMatching::const_iterator& it){
    return make_tuple(it.original(),it.target());
}

object nextValues(core::StringMatching::const_iterator& it){
    it.increment();
    return values(it);
}

void export_StringMatching(){


    scope s = class_<core::StringMatching>
	("StringMatching", init<>("StringMatching()"))
	// .def("__str__", &StringMatching::str)
	// .def("__repr__",&StringMatching::repr)
	.def("begin",  &core::StringMatching::begin)
	.def("end", &core::StringMatching::end)
	// .def("__len__", &Module::argSize)
	.def("append", &core::StringMatching::append)
	.def("addIdentity", &core::StringMatching::addIdentity)
	;

  class_<core::StringMatching::const_iterator>
	("const_iterator", no_init)
	 .def("increment", &core::StringMatching::const_iterator::increment)
	 .def("values", &values)
	 .def("original", &core::StringMatching::const_iterator::original, return_value_policy<return_by_value>())
	 .def("target", &core::StringMatching::const_iterator::target,return_value_policy<return_by_value>())
	 .def("next", &core::StringMatching::const_iterator::next,return_value_policy<return_by_value>())
	 .def("nextValues", &nextValues)
	;

}

} // namespace lpy::python::wrapper
