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
#include "../axialtree.h"
#include "interpretation.h"
#include "../lsyscontext.h"
#include "../../core/tracker.h"
#include "../../render/turtle.h"
#include <sstream>

namespace lpy::python {

PGL_USING_NAMESPACE
TOOLS_USING_NAMESPACE


/*
std::string StringInterpreter::help(const std::string& command){
    std::stringstream stream;
  if(command.empty()){
	for (std::vector<std::pair<std::string,std::string> >::const_iterator i =__comments.begin();
	i != __comments.end(); i++)
	  stream << i->first << " : "<< i->second << std::endl;
  }
  else{
	std::vector<std::pair<std::string,std::string> >::const_iterator i =__comments.begin();
	for (;i != __comments.end() && i->first != command ;)i++;
	if (i !=  __comments.end())
	  stream << i->first << " : "<< i->second << std::endl;
  }
  return stream.str();
}*/




/*---------------------------------------------------------------------------*/

std::string helpTurtle(const std::string& command){
  core::ModuleClassPtr m = core::ModuleClassTable::get().find(command);
  if (m) return m->getDocumentation();
  else return "";
}

/*---------------------------------------------------------------------------*/

inline bool cmp_modclass(const core::ModuleClassPtr& a, const core::ModuleClassPtr& b)
{  return a->getCategory() < b->getCategory(); }

std::string helpTurtle() {
    std::stringstream stream;
	core::ModuleClassList pf = core::ModuleClass::getPredefinedClasses();
	stable_sort(pf.begin(),pf.end(),cmp_modclass);
	core::ModuleClass::eCategory pcat = core::ModuleClass::eNone;
	for(core::ModuleClassList::const_iterator it = pf.begin(); it != pf.end(); ++it)
	{
	  const core::ModuleClassPtr& m = *it;
	  // if (m == ModuleClass::None) continue;
	  core::ModuleClass::eCategory ccat = m->getCategory();
	  if(ccat != pcat){
		  stream << core::ModuleClass::getCategoryName(ccat) << std::endl;
		  pcat = ccat;
	  }
	  stream << m->name;
	  if (!m->aliases.empty()){
		  stream << " ( ";
		  for(std::vector<std::string>::const_iterator ita = m->aliases.begin();
			  ita != m->aliases.end(); ++ita){
			if (ita != m->aliases.begin()) stream << ", ";
			stream << *ita;
		  }
		  stream << " )";
	  }
	  stream << " : "<< m->getDocumentation() << std::endl;
	}
	return stream.str();
}


/*---------------------------------------------------------------------------*/

void turtle_interpretation(core::AxialTree& tree, Turtle& turtle){
  turtle.start();
  turtle.setId(0);
  turtle_do_interpretation(tree, turtle);
}

void turtle_do_interpretation(core::AxialTree& tree, Turtle& turtle){
  turtle_partial_interpretation(tree,turtle);
  
  turtle.stop();
  if (!turtle.emptyStack()){
      printf("Turtle stack size : %lu\n",turtle.getStack().size());
      LsysError("Ill-formed string: unmatched brackets");
  }
}

void turtle_partial_interpretation(core::AxialTree& tree, Turtle& turtle){
  core::render::interpretCommands(tree, turtle, [&](core::ParamModule& module) { interpretTreeModule(module, turtle); });
}

void turtle_interpretation(core::AxialTree& tree, Turtle& turtle, const core::StringMatching& matching){
  turtle.start();
  core::StringMatching::const_iterator _iditer = matching.begin();
  turtle.setId(*_iditer);
  for(core::AxialTree::iterator _it = tree.begin();_it != tree.end(); ++_it,++_iditer){
        interpretTreeModule(*_it, turtle);
        if(turtle.getId() != Shape::NOID)turtle.setId(*_iditer);
  }
  turtle.stop();
  if (!turtle.emptyStack()){
      printf("Turtle stack size : %lu\n",turtle.getStack().size());
	LsysError("Ill-formed string: unmatched brackets");
  }
}

/*---------------------------------------------------------------------------*/

} // namespace lpy::python
