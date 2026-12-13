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

#ifndef __plot_string_h__
#define __plot_string_h__

#include "../../core/stringmatching.h"
#include "../../core/render/plot.h"
#include <plantgl/scenegraph/scene/scene.h>
#include <plantgl/algo/modelling/pglturtle.h>

namespace lpy::core { class AxialTree; }

namespace lpy::python {



/*---------------------------------------------------------------------------*/

using core::render::PlotFunction;
using core::render::GetSelectFunction;
using core::render::SaveImageFunction;
using core::render::WaitSelectFunction;
using core::render::DisplayMessageFunction;
using core::render::registerGetSelectionFunction;
using core::render::cleanGetSelectionFunction;
using core::render::registerSaveImageFunction;
using core::render::cleanSaveImageFunction;
using core::render::registerWaitSelectionFunction;
using core::render::cleanWaitSelectionFunction;
using core::render::registerDisplayMessageFunction;
using core::render::cleanDisplayMessageFunction;
using core::render::getSelection;
using core::render::saveImage;
using core::render::waitSelection;
using core::render::displayMessage;
using core::render::registerPglPlotFunction;
using core::render::cleanPglPlotFunction;
using core::render::plot;

void LPY_PYTHON_API plot(core::AxialTree& tree);
void LPY_PYTHON_API plot(core::AxialTree& tree, PGL::PglTurtle& turtle);

void LPY_PYTHON_API plot(core::AxialTree& tree, core::StringMatching& matching);
void LPY_PYTHON_API plot(core::AxialTree& tree, core::StringMatching& matching, PGL::PglTurtle& turtle);

PGL(ScenePtr) LPY_PYTHON_API scene(core::AxialTree& tree);
PGL(ScenePtr) LPY_PYTHON_API scene(core::AxialTree& tree, PGL::PglTurtle& turtle);

PGL(ScenePtr) LPY_PYTHON_API scene(core::AxialTree& tree, core::StringMatching& matching);
PGL(ScenePtr) LPY_PYTHON_API scene(core::AxialTree& tree, core::StringMatching& matching, PGL::PglTurtle& turtle);

/*---------------------------------------------------------------------------*/

} // namespace lpy::python

#endif


