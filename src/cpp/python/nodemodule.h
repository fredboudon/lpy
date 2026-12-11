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

#ifndef __lpy_node_module_h__
#define __lpy_node_module_h__

#include "axialtree_io.h"

namespace lpy::python {

/*---------------------------------------------------------------------------*/

class LPY_PYTHON_API NodeModule : public ParamModule  {
public:

  virtual ~NodeModule();

  inline NodeModule parent() const
  { return make_node(core::parent(__pos,__beg,__end, __filter));}

  inline std::vector<NodeModule> children() const
  { return make_nodes(core::children(__pos,__end, __filter)); }

  inline std::vector<NodeModule> lateral_children() const
  { return make_nodes(core::lateral_children(__pos,__end, __filter)); }

  inline NodeModule direct_child() const
  { return make_node(core::direct_child(__pos,__end, __filter)); }

  inline NodeModule complex(int scale) const
  {  return make_node(core::complex(__pos,scale,__beg,__end, __filter)); }

  inline NodeModule complex() const
  { return complex(scale()+1); }

  inline std::vector<NodeModule> components() const
  {  return make_nodes(core::components(__pos,__end, __filter)); }

  inline std::vector<NodeModule> components_at_scale(int scale) const
  {  return make_nodes(core::components_at_scale(__pos, scale, __end, __filter)); }

  inline bool isRoot() const
  { return __pos == __beg; }

  inline bool isValid() const
  { return __pos != __end; }

  inline size_t position() const
  { return std::distance(__beg,__pos); }

  static NodeModule generate(core::AxialTree::const_iterator pos,
             core::AxialTree::const_iterator beg,
             core::AxialTree::const_iterator end,
             const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr());

  NodeModule(core::AxialTree::const_iterator pos,
             core::AxialTree::const_iterator beg,
             core::AxialTree::const_iterator end,
             const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr());

protected:

  inline std::vector<NodeModule> make_nodes(const std::vector<core::AxialTree::const_iterator>& pos) const
  { 
	  std::vector<NodeModule> res;
	  for(std::vector<core::AxialTree::const_iterator>::const_iterator itpos = pos.begin(); itpos != pos.end(); ++itpos)
		  res.push_back(NodeModule(*itpos,__beg,__end, __filter));
	  return res;
  }
  inline NodeModule make_node(const core::AxialTree::const_iterator& pos) const
  { 
	  return NodeModule(pos,__beg,__end, __filter);
  }

 /* NodeModule(core::AxialTree::const_iterator beg,
			 core::AxialTree::const_iterator end);*/

  core::AxialTree::const_iterator __pos;
  core::AxialTree::const_iterator __beg;
  core::AxialTree::const_iterator __end;
  core::ConsiderFilterPtr         __filter;

private:
  NodeModule();

};

/*---------------------------------------------------------------------------*/


} // namespace lpy::python

/*---------------------------------------------------------------------------*/
#endif
