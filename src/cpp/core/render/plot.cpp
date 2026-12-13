// SPDX-License-Identifier: GPL-2.0-or-later
#include "plot.h"
#include <plantgl/gui/viewer/pglapplication.h>

namespace lpy::core::render {
PGL_USING_NAMESPACE
namespace {
constexpr PlotFunction defaultPlot = &PGLViewerApplication::display;
PlotFunction display = defaultPlot;
}

void registerPglPlotFunction(PlotFunction function) { display = function; }
void cleanPglPlotFunction() { display = defaultPlot; }
void plot(const PGL::ScenePtr& scene) { display(scene); }

static GetSelectFunction __GETSELECT = &ViewerApplication::getSelection;

void registerGetSelectionFunction(GetSelectFunction func)
{
    __GETSELECT = func;
}

void cleanGetSelectionFunction()
{
    __GETSELECT = &PGLViewerApplication::getSelection;
}

std::vector<uint_t> getSelection()
{
    return __GETSELECT();
}

/*---------------------------------------------------------------------------*/

static WaitSelectFunction DEFAULTWAITSELECT =
#if PGL_VERSION >= 0x020B01
	&ViewerApplication::waitSelection;
#else
	NULL;
#endif

static WaitSelectFunction __WAITSELECT = DEFAULTWAITSELECT;

void registerWaitSelectionFunction(WaitSelectFunction func)
{
    __WAITSELECT = func;
}

void cleanWaitSelectionFunction()
{
	__WAITSELECT = DEFAULTWAITSELECT;
}

uint_t waitSelection(const std::string& txt)
{
    return __WAITSELECT ? __WAITSELECT(txt) : UINT32_MAX;
}

/*---------------------------------------------------------------------------*/



static void DEFAULTDISPLAYMESSAGE(const std::string& txt) {
    if (display == defaultPlot) ViewerApplication::showMessage(txt);
}

static DisplayMessageFunction __DISPLAYMESSAGE = &DEFAULTDISPLAYMESSAGE;

void registerDisplayMessageFunction(DisplayMessageFunction func)
{
    __DISPLAYMESSAGE = func;
}

void cleanDisplayMessageFunction()
{
	__DISPLAYMESSAGE = &DEFAULTDISPLAYMESSAGE;
}

void displayMessage(const std::string& txt)
{
	__DISPLAYMESSAGE(txt);
}

/*---------------------------------------------------------------------------*/

static void pglSaveImage(const std::string& fname, const std::string& format)
{ ViewerApplication::saveImage(fname,format); }

static SaveImageFunction __SAVEIMAGE = &pglSaveImage;

void registerSaveImageFunction(SaveImageFunction func)
{
    __SAVEIMAGE = func;
}

void cleanSaveImageFunction()
{
    __SAVEIMAGE = &pglSaveImage;
}

void saveImage(const std::string& fname, const std::string& format)
{
    return __SAVEIMAGE(fname,format);
}

/*---------------------------------------------------------------------------*/


PGL::ScenePtr scene(AxialTree& tree, PGL::PglTurtle& turtle, const TurtleAdapter& adapter, TreeInterpreter::Error error) {
    return makeScene(turtle, [&](PGL::PglTurtle& target) {
        TreeInterpreter(target, adapter, error).run(tree);
    });
}

PGL::ScenePtr scene(AxialTree& tree, const StringMatching& matching, PGL::PglTurtle& turtle,
                    const TurtleAdapter& adapter, TreeInterpreter::Error error) {
    return makeScene(turtle, [&](PGL::PglTurtle& target) {
        TreeInterpreter(target, adapter, error).run(tree, matching);
    });
}

void plot(AxialTree& tree, PGL::PglTurtle& turtle, const TurtleAdapter& adapter, TreeInterpreter::Error error) {
    plotScene([&] { return scene(tree, turtle, adapter, error); });
}

void plot(AxialTree& tree, const StringMatching& matching, PGL::PglTurtle& turtle,
          const TurtleAdapter& adapter, TreeInterpreter::Error error) {
    plotScene([&] { return scene(tree, matching, turtle, adapter, error); });
}

} // namespace lpy::core::render
