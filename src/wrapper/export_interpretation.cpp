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

#include "python/plot/interpretation.h"
#include "python/axialtree_io.h"

#include <boost/python.hpp>

namespace lpy::python::wrapper {
using namespace boost::python;
PGL_USING_NAMESPACE

void export_Interpretation()
{
  def("helpTurtle",(std::string(*)())&lpy::python::helpTurtle);
  def("helpTurtle",(std::string(*)(const std::string&))&lpy::python::helpTurtle);
  def("turtle_interpretation",(void(*)(core::AxialTree&,Turtle&))&lpy::python::turtle_interpretation);
  def("turtle_partial_interpretation",(void(*)(core::AxialTree&,Turtle&))&lpy::python::turtle_partial_interpretation);
  def("turtle_interpretation",(void(*)(core::AxialTree&,Turtle&,const core::StringMatching&))&lpy::python::turtle_interpretation);
}

} // namespace lpy::python::wrapper
