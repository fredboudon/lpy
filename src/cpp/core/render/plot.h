// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../lpy_config.h"
#include <plantgl/scenegraph/scene/scene.h>

namespace lpy::core::render {

using PlotFunction = void (*)(const PGL::ScenePtr&);
LPY_API void registerPglPlotFunction(PlotFunction function);
LPY_API void cleanPglPlotFunction();
LPY_API void plot(const PGL::ScenePtr& scene);

} // namespace lpy::core::render
