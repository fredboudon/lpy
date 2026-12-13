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

#ifndef __lpy_axialtree_h__
#define __lpy_axialtree_h__

#include <vector>
#include "module.h"
#include "patternmodule.h"
#include "../core/axialtree.h"
#include "../core/global.h"


namespace lpy::python {

/*---------------------------------------------------------------------------*/

using core::AxialTree;

LPY_PYTHON_API core::AxialTree parseAxialTree(const std::string& source);
LPY_PYTHON_API core::AxialTree axialTreeFromList(const boost::python::list& modules);
LPY_PYTHON_API std::string moduleString(const core::ParamModule& module, bool repr = false);
LPY_PYTHON_API std::string axialTreeString(core::AxialTree::const_iterator first, core::AxialTree::const_iterator last, bool repr = false);
inline std::string axialTreeString(const core::AxialTree& tree) { return axialTreeString(tree.begin(), tree.end()); }

} // namespace lpy::python
#endif
