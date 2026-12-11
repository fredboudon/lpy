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

#include "axialtree_io.h"
#include "lsyscontext.h"
#include "matching.h"
#include "../core/contextquery.h"


#ifndef __lstring_matcher_h__
#define __lstring_matcher_h__

namespace lpy::python {

/*---------------------------------------------------------------------------*/


class LstringMatcher : public TOOLS(RefCountObject) {
public:
    using Query = core::ContextQuery<MatchingEngine>;
    Query& query() { return query_; }

	LstringMatcher(core::AxialTree::const_iterator _begin,
				   core::AxialTree::const_iterator _end,
				   core::AxialTree::const_iterator _leftpos,
				   core::AxialTree::const_iterator _rightpos,
				   core::AxialTree::const_iterator _rightlastmatch,
                   const core::ConsiderFilterPtr filter,
                   core::AxialTree::IteratorMap* iteratormap);

	void set(core::AxialTree::const_iterator _begin,
			 core::AxialTree::const_iterator _end,
			 core::AxialTree::const_iterator _leftpos,
			 core::AxialTree::const_iterator _rightpos,
			 core::AxialTree::const_iterator _rightlastmatch,
             const core::ConsiderFilterPtr filter,
             core::AxialTree::IteratorMap* iteratormap);

	bool pInLeftContext(size_t patternid, boost::python::dict& args);
	bool inLeftContext(const PatternString& pattern, boost::python::dict& args);

	bool pInRightContext(size_t patternid, boost::python::dict& args);
	bool inRightContext(const PatternString& pattern, boost::python::dict& args);
private:
    Query query_;
};

typedef RCPtr<LstringMatcher> LstringMatcherPtr;

class LsysContext;

struct LstringMatcherMaintainer {
    LstringMatcherMaintainer(const LstringMatcherPtr& matcher, LsysContext* context = nullptr);
private:
    LstringMatcherPtr matcher_;
    core::ContextQueryScope<LstringMatcher::Query> scope_;
};
/*---------------------------------------------------------------------------*/

} // namespace lpy::python

#endif
