// SPDX-License-Identifier: GPL-2.0-or-later
#include "plot.h"
#include <plantgl/gui/viewer/pglapplication.h>

namespace lpy::core::render {
namespace {
PlotFunction display = &PGLViewerApplication::display;
}

void registerPglPlotFunction(PlotFunction function) { display = function; }
void cleanPglPlotFunction() { display = &PGLViewerApplication::display; }
void plot(const PGL::ScenePtr& scene) { display(scene); }

} // namespace lpy::core::render
