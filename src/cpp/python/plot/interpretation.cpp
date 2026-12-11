/* 
# ---------------------------------------------------------------------------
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

#include "../module.h"
#include "../axialtree_io.h"
#include "interpretation.h"
#include "../lsyscontext.h"
#include "../../core/tracker.h"
#include "../../core/render/axialtree.h"
#include <sstream>

namespace lpy::python {

PGL_USING_NAMESPACE
TOOLS_USING_NAMESPACE


namespace {
core::render::TreeInterpreter interpreter(Turtle& turtle) {
    return {turtle, pythonTurtleAdapter, LsysError};
}
}

void turtle_interpretation(core::AxialTree& tree, Turtle& turtle) {
    interpreter(turtle).run(tree);
}

void turtle_do_interpretation(core::AxialTree& tree, Turtle& turtle) {
    auto visitor = interpreter(turtle);
    visitor.commands(tree);
    visitor.stop();
}

void turtle_partial_interpretation(core::AxialTree& tree, Turtle& turtle) {
    interpreter(turtle).commands(tree);
}

void turtle_interpretation(core::AxialTree& tree, Turtle& turtle, const core::StringMatching& matching) {
    interpreter(turtle).run(tree, matching);
}

/*---------------------------------------------------------------------------*/

} // namespace lpy::python
