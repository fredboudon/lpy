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

#ifndef __matching_h__
#define __matching_h__

#include "axialtree_io.h"
#include "patternstring.h"
#include <boost/python.hpp>

namespace lpy::python {

/*---------------------------------------------------------------------------*/

class LPY_PYTHON_API MatchingEngine {

public:
    using Iterator = core::AxialTree::const_iterator;
    using IteratorMap = core::AxialTree::IteratorMap;
    using Filter = core::ConsiderFilterPtr;
    using Arguments = ArgList;
    using PatternString = lpy::python::PatternString;

    enum eModuleMatchingMethod {
            eMSimple = 0,
            eMWithStar,
            eMWithStarNValueConstraint,
            eDefaultModuleMatching = eMWithStarNValueConstraint
      };

  static void setModuleMatchingMethod(eModuleMatchingMethod);
  static eModuleMatchingMethod getModuleMatchingMethod();

  static void setInheritanceModuleMatchingActivated(bool b);
  static bool isInheritanceModuleMatchingActivated();

  enum eStringMatchingMethod {
            eString = 0,
            eAxialTree,
            eMLevelAxialTree,
            eMScaleAxialTree,
            eDefaultStringMatching = eAxialTree
  };

  static void setStringMatchingMethod(eStringMatchingMethod);
  static eStringMatchingMethod getStringMatchingMethod();

public:
    static bool compatible_classes(const core::ModuleClassPtr& module,
                             const core::ModuleClassPtr& pattern) ;

    static bool module_match(const core::ParamModule& module,
                             const PatternModule& pattern,
                             ArgList& params) ;


    static bool match(core::AxialTree::const_iterator  matching_start,
               core::AxialTree::const_iterator  string_begin,
               core::AxialTree::const_iterator  string_end,
               PatternString::const_iterator  pattern_begin,
               PatternString::const_iterator  pattern_end,
               core::AxialTree::const_iterator& matching_end,
               core::AxialTree::const_iterator& last_matched,
               const core::ConsiderFilterPtr filter,
               ArgList& params) ;

    static bool reverse_match(core::AxialTree::const_iterator matching_start,
                     core::AxialTree::const_iterator  string_begin,
                     core::AxialTree::const_iterator  string_end,
                     PatternString::const_reverse_iterator  pattern_rbegin,
                     PatternString::const_reverse_iterator  pattern_rend,
                     core::AxialTree::const_iterator& matching_end,
                     const core::ConsiderFilterPtr filter,
                     ArgList& params);


    static bool right_match(core::AxialTree::const_iterator  matching_start,
        core::AxialTree::const_iterator  string_begin,
        core::AxialTree::const_iterator  string_end,
        PatternString::const_iterator  pattern_begin,
        PatternString::const_iterator  pattern_end,
        core::AxialTree::const_iterator&  last_matched,
        core::AxialTree::const_iterator&  matching_end,
        const core::ConsiderFilterPtr filter,
        ArgList& params, core::AxialTree::IteratorMap* itermap = NULL);

    static bool left_match(core::AxialTree::const_iterator  matching_start,
                    core::AxialTree::const_iterator  string_begin,
                    core::AxialTree::const_iterator  string_end,
                    PatternString::const_reverse_iterator  pattern_rbegin,
                    PatternString::const_reverse_iterator  pattern_rend,
                    core::AxialTree::const_iterator& matching_end,
                    const core::ConsiderFilterPtr filter,
                    ArgList& params, core::AxialTree::IteratorMap* itermap = NULL);
};

/*---------------------------------------------------------------------------*/

class LPY_PYTHON_API MatchingImplementation : public MatchingEngine {
public:
    static bool simple_module_matching(const core::ParamModule& module,
                                       const PatternModule& pattern,
                                       ArgList& l);

    static bool module_matching_with_star(const core::ParamModule& module,
                                          const PatternModule& pattern,
                                          ArgList& l);

    static bool module_matching_with_star_and_valueconstraints(const core::ParamModule& module,
                                          const PatternModule& pattern,
                                          ArgList& l);

    static bool string_exact_match(core::AxialTree::const_iterator  matching_start,
                             core::AxialTree::const_iterator  string_begin,
                             core::AxialTree::const_iterator  string_end,
                             PatternString::const_iterator  pattern_begin,
                             PatternString::const_iterator  pattern_end,
                             core::AxialTree::const_iterator& matching_end,
                             core::AxialTree::const_iterator& last_matched,
                             const core::ConsiderFilterPtr filter,
                             ArgList& params) ;

    static bool string_exact_reverse_match(core::AxialTree::const_iterator matching_start,
                                     core::AxialTree::const_iterator  string_begin,
                                     core::AxialTree::const_iterator  string_end,
                                     PatternString::const_reverse_iterator  pattern_rbegin,
                                     PatternString::const_reverse_iterator  pattern_rend,
                                     core::AxialTree::const_iterator& matching_end,
                                     const core::ConsiderFilterPtr filter,
                                     ArgList& params);

    static bool string_right_match(core::AxialTree::const_iterator  matching_start,
                                 core::AxialTree::const_iterator  string_begin,
                                 core::AxialTree::const_iterator  string_end,
                                 PatternString::const_iterator  pattern_begin,
                                 PatternString::const_iterator  pattern_end,
                                 core::AxialTree::const_iterator&  last_matched,
                                 core::AxialTree::const_iterator& matching_end,
                                 const core::ConsiderFilterPtr filter,
                                 ArgList& params, core::AxialTree::IteratorMap* itermap = NULL);

    static bool string_left_match(core::AxialTree::const_iterator matching_start,
                                     core::AxialTree::const_iterator  string_begin,
                                     core::AxialTree::const_iterator  string_end,
                                     PatternString::const_reverse_iterator  pattern_rbegin,
                                     PatternString::const_reverse_iterator  pattern_rend,
                                     core::AxialTree::const_iterator& matching_end,
                                     const core::ConsiderFilterPtr filter,
                                     ArgList& params, core::AxialTree::IteratorMap* itermap = NULL);

    static bool tree_right_match(core::AxialTree::const_iterator  matching_start,
                                 core::AxialTree::const_iterator  string_begin,
                                 core::AxialTree::const_iterator  string_end,
                                 PatternString::const_iterator  pattern_begin,
                                 PatternString::const_iterator  pattern_end,
                                 core::AxialTree::const_iterator&  last_matched,
                                 core::AxialTree::const_iterator& matching_end,
                                 const core::ConsiderFilterPtr filter,
                                 ArgList& params, core::AxialTree::IteratorMap* itermap = NULL);

    static bool tree_left_match(core::AxialTree::const_iterator  matching_start,
                                core::AxialTree::const_iterator  string_begin,
                                core::AxialTree::const_iterator  string_end,
                                PatternString::const_reverse_iterator  pattern_rbegin,
                                PatternString::const_reverse_iterator  pattern_rend,
                                core::AxialTree::const_iterator& matching_end,
                                 const core::ConsiderFilterPtr filter,
                                ArgList& params, core::AxialTree::IteratorMap* itermap = NULL);

    static bool mstree_left_match(core::AxialTree::const_iterator  matching_start,
                                core::AxialTree::const_iterator  string_begin,
                                core::AxialTree::const_iterator  string_end,
                                PatternString::const_reverse_iterator  pattern_rbegin,
                                PatternString::const_reverse_iterator  pattern_rend,
                                core::AxialTree::const_iterator& matching_end,
                                 const core::ConsiderFilterPtr filter,
                                ArgList& params, core::AxialTree::IteratorMap* itermap = NULL);

    static bool mltree_left_match(core::AxialTree::const_iterator  matching_start,
                                core::AxialTree::const_iterator  string_begin,
                                core::AxialTree::const_iterator  string_end,
                                PatternString::const_reverse_iterator  pattern_rbegin,
                                PatternString::const_reverse_iterator  pattern_rend,
                                core::AxialTree::const_iterator& matching_end,
                                 const core::ConsiderFilterPtr filter,
                                ArgList& params, core::AxialTree::IteratorMap* itermap = NULL);

    static bool mstree_right_match(core::AxialTree::const_iterator  matching_start,
                                 core::AxialTree::const_iterator  string_begin,
                                 core::AxialTree::const_iterator  string_end,
                                 PatternString::const_iterator  pattern_begin,
                                 PatternString::const_iterator  pattern_end,
                                 core::AxialTree::const_iterator&  last_matched,
                                 core::AxialTree::const_iterator& matching_end,
                                 const core::ConsiderFilterPtr filter,
                                 ArgList& params, core::AxialTree::IteratorMap* itermap = NULL);

    static bool mltree_right_match(core::AxialTree::const_iterator  matching_start,
                                 core::AxialTree::const_iterator  string_begin,
                                 core::AxialTree::const_iterator  string_end,
                                 PatternString::const_iterator  pattern_begin,
                                 PatternString::const_iterator  pattern_end,
                                 core::AxialTree::const_iterator&  last_matched,
                                 core::AxialTree::const_iterator& matching_end,
                                 const core::ConsiderFilterPtr filter,
                                 ArgList& params, core::AxialTree::IteratorMap* itermap = NULL);
};

/*---------------------------------------------------------------------------*/

} // namespace lpy::python

#endif
