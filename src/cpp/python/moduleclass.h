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

#ifndef __LSYS_MODULECLASS_H__
#define __LSYS_MODULECLASS_H__

#include "../core/moduleclass.h"
#include "modulevtable.h"
#include <plantgl/algo/modelling/turtle.h>

LPY_BEGIN_NAMESPACE
class ParamModule;

// Shared classes keep their historical names in the LPy API.
using core::ModuleClass;
using core::ModuleClassList;
using core::ModuleClassPtr;
using core::ModuleClassTable;
using core::ParameterNameDict;

namespace python {
void initializeModuleClasses();
void clearModuleClasses();
ModuleClassPtr parseModuleClass(std::string::const_iterator begin, std::string::const_iterator end,
                                std::size_t& length);
void interpretModule(const ModuleClass& type, ParamModule& module, PGL::Turtle& turtle);
} // namespace python
namespace python {
using LPY(ModuleClass);
using LPY(ModuleClassList);
using LPY(ModuleClassPtr);
using LPY(ModuleClassTable);
} // namespace python
LPY_END_NAMESPACE

#endif
