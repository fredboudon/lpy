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

#include "plot.h"
#include "../axialtree.h"
#include "interpretation.h"
#include "../lsyscontext.h"
#include <plantgl/gui/viewer/pglapplication.h>

namespace lpy::python {


PGL_USING_NAMESPACE
TOOLS_USING_NAMESPACE

/*---------------------------------------------------------------------------*/

static PlotFunction __PLOT = &PGLViewerApplication::display;

void registerPglPlotFunction(PlotFunction func)
{
    __PLOT = func;
}

void cleanPglPlotFunction()
{
    __PLOT = &PGLViewerApplication::display;
}

void plot(const PGL(ScenePtr)& s)
{
    __PLOT(s);
}

/*---------------------------------------------------------------------------*/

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
#if PGL_VERSION >= 0x020B01
	if (__WAITSELECT != NULL)
#endif
		return __WAITSELECT(txt);
#if PGL_VERSION >= 0x020B01
	else return UINT32_MAX;
#endif
}

/*---------------------------------------------------------------------------*/



static void DEFAULTDISPLAYMESSAGE(const std::string& txt) { ViewerApplication::showMessage(txt); }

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

void plot(core::AxialTree& tree){
  plot(tree,LsysContext::currentContext()->turtle);
}

void plot(core::AxialTree& tree, PglTurtle& turtle){
  // PGLViewerApplication::display(scene(tree,turtle));
  __PLOT(scene(tree,turtle));
}

void plot(core::AxialTree& tree,core::StringMatching& matching){
  plot(tree,matching,LsysContext::currentContext()->turtle);
}

void plot(core::AxialTree& tree,core::StringMatching& matching, PglTurtle& turtle){
  // PGLViewerApplication::display(scene(tree,turtle));
  __PLOT(scene(tree,matching,turtle));
}

/*---------------------------------------------------------------------------*/

ScenePtr scene(core::AxialTree& tree){
  return scene(tree,LsysContext::currentContext()->turtle);
}

ScenePtr scene(core::AxialTree& tree, PglTurtle& turtle){
  turtle_interpretation(tree,turtle);
  return turtle.getScene();
}

ScenePtr scene(core::AxialTree& tree,core::StringMatching& matching){
  return scene(tree,matching,LsysContext::currentContext()->turtle);
}

ScenePtr scene(core::AxialTree& tree,core::StringMatching& matching, PglTurtle& turtle){
  turtle_interpretation(tree,turtle,matching);
  return turtle.getScene();
}

/*---------------------------------------------------------------------------*/

} // namespace lpy::python
