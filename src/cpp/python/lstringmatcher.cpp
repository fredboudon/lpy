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

#include "lstringmatcher.h"
#include "matching.h"

namespace lpy::python {


/*---------------------------------------------------------------------------*/

LstringMatcher::LstringMatcher(core::AxialTree::const_iterator _begin,
				   core::AxialTree::const_iterator _end,
				   core::AxialTree::const_iterator _leftpos,
				   core::AxialTree::const_iterator _rightpos,
				   core::AxialTree::const_iterator _rightlastmatch,
                   const core::ConsiderFilterPtr   _filter,
                   core::AxialTree::IteratorMap*   _iteratormap):
  query_(_begin, _end, _leftpos, _rightpos, _rightlastmatch, _filter, _iteratormap)
{
}

/*---------------------------------------------------------------------------*/

void
LstringMatcher::set(core::AxialTree::const_iterator _begin,
					 core::AxialTree::const_iterator _end,
					 core::AxialTree::const_iterator _leftpos,
					 core::AxialTree::const_iterator _rightpos,
					 core::AxialTree::const_iterator _rightlastmatch,
                     const core::ConsiderFilterPtr   _filter,
                     core::AxialTree::IteratorMap*   _iteratormap)
{
    query_ = {_begin, _end, _leftpos, _rightpos, _rightlastmatch, _filter, _iteratormap};
}

/*---------------------------------------------------------------------------*/
bool LstringMatcher::pInLeftContext(size_t patternid, boost::python::dict& args)
{
   PatternString leftcontext = PatternStringManager::get().get_pattern(patternid);
   return inLeftContext(leftcontext,args);
}

bool LstringMatcher::inLeftContext(const PatternString& pattern, boost::python::dict& args)
{
    const auto values = query_.left(pattern);
    if (!values) return false;
    core::ContextQuery<MatchingEngine>::forEachCapture(pattern, *values,
        [&](const std::string& name, const boost::python::object& value) { args[name] = value; });
    return true;
}

/*---------------------------------------------------------------------------*/


bool LstringMatcher::pInRightContext(size_t patternid, boost::python::dict& args)
{
   PatternString pattern = PatternStringManager::get().get_pattern(patternid);
   return inRightContext(pattern,args);
}

bool LstringMatcher::inRightContext(const PatternString& pattern, boost::python::dict& args)
{
    const auto values = query_.right(pattern);
    if (!values) return false;
    core::ContextQuery<MatchingEngine>::forEachCapture(pattern, *values,
        [&](const std::string& name, const boost::python::object& value) { args[name] = value; });
    return true;
}

/*---------------------------------------------------------------------------*/

LstringMatcherMaintainer::LstringMatcherMaintainer(const LstringMatcherPtr& lmatcher, LsysContext * _context) : 
        context(_context?_context:LsysContext::current())
{ 
    context->registerLstringMatcher(lmatcher); 
}

LstringMatcherMaintainer::~LstringMatcherMaintainer() 
{ 
    context->registerLstringMatcher();  
}

/*---------------------------------------------------------------------------*/

} // namespace lpy::python
