// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "axialtree.h"
#include "scene_cache.h"
#include "../lsyscontext.h"
#include <plantgl/scenegraph/scene/scene.h>

namespace lpy::core::render {

using PlotFunction = void (*)(const PGL::ScenePtr&);
LPY_API void registerPglPlotFunction(PlotFunction function);
LPY_API void cleanPglPlotFunction();
LPY_API void plot(const PGL::ScenePtr& scene);

template<class Interpret>
PGL::ScenePtr makeScene(PGL::PglTurtle& turtle, Interpret interpret) {
    interpret(turtle);
    return turtle.getScene();
}

template<class SceneProvider>
PGL::ScenePtr callbackScene(bool displayFrame, SceneProvider scene) {
    return displayFrame ? scene() : PGL::ScenePtr{};
}

template<class SceneProvider, class PostDraw = void (*)(DerivationHook)>
void plotScene(SceneProvider scene, PostDraw postDraw = +[](DerivationHook) {}) {
    plot(scene());
    postDraw(DerivationHook::PostDraw);
}

template<class Interpret, class PostDraw, class Tree>
void plotWorkingTree(Tree& tree, const SceneCache& cache, bool reuseScene,
                     Interpret interpret, PostDraw postDraw) {
    plotScene([&] {
        return cache.reuseOrCompute(reuseScene, [&] { return interpret(tree); });
    }, postDraw);
}

typedef std::vector<uint_t> (*GetSelectFunction)();
typedef void (*SaveImageFunction)(const std::string&, const std::string&);
typedef uint_t (*WaitSelectFunction)(const std::string&);
typedef void (*DisplayMessageFunction)(const std::string&);

void LPY_API registerGetSelectionFunction(GetSelectFunction func);
void LPY_API cleanGetSelectionFunction();
void LPY_API registerSaveImageFunction(SaveImageFunction func);
void LPY_API cleanSaveImageFunction();
void LPY_API registerWaitSelectionFunction(WaitSelectFunction func);
void LPY_API cleanWaitSelectionFunction();
void LPY_API registerDisplayMessageFunction(DisplayMessageFunction func);
void LPY_API cleanDisplayMessageFunction();

std::vector<uint_t> LPY_API getSelection();
void LPY_API saveImage(const std::string&, const std::string& format = "PNG");
uint_t LPY_API waitSelection(const std::string&);
void LPY_API displayMessage(const std::string& txt);

LPY_API PGL::ScenePtr scene(AxialTree&, PGL::PglTurtle&, const TurtleAdapter&, TreeInterpreter::Error);
LPY_API PGL::ScenePtr scene(AxialTree&, const StringMatching&, PGL::PglTurtle&, const TurtleAdapter&, TreeInterpreter::Error);
inline PGL::ScenePtr sceneFromCommands(const AxialTree& source, PGL::PglTurtle& turtle,
                                      const TurtleAdapter& adapter, TreeInterpreter::Error error) {
    auto working = source;
    return scene(working, turtle, adapter, error);
}
LPY_API void plot(AxialTree&, PGL::PglTurtle&, const TurtleAdapter&, TreeInterpreter::Error);
LPY_API void plot(AxialTree&, const StringMatching&, PGL::PglTurtle&, const TurtleAdapter&, TreeInterpreter::Error);

} // namespace lpy::core::render
