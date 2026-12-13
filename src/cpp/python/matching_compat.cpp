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

#include "matching_backend.h"
#include "matching.h"

namespace lpy::python {
namespace {
using Engine = detail::PythonMatchingEngine;
}

bool MatchingImplementation::simple_module_matching(
    const core::ParamModule& module,
    const PatternModule& pattern,
    ArgList& l)
{
    return Engine::module_match(module, pattern, l, Engine::eMSimple);
}

bool MatchingImplementation::module_matching_with_star(
    const core::ParamModule& module,
    const PatternModule& pattern,
    ArgList& l)
{
    return Engine::module_match(module, pattern, l, Engine::eMWithStar);
}

bool MatchingImplementation::module_matching_with_star_and_valueconstraints(
    const core::ParamModule& module,
    const PatternModule& pattern,
    ArgList& l)
{
    return Engine::module_match(module, pattern, l, Engine::eMWithStarNValueConstraint);
}

bool MatchingImplementation::string_exact_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& matching_end,
    core::AxialTree::const_iterator& last_matched,
    const core::ConsiderFilterPtr filter,
    ArgList& params)
{
    return Engine::match(matching_start, string_begin, string_end, pattern_begin, pattern_end, matching_end, last_matched, filter, params);
}

bool MatchingImplementation::string_exact_reverse_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params)
{
    return Engine::reverse_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params);
}

bool MatchingImplementation::string_right_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& last_matched,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::right_match(matching_start, string_begin, string_end, pattern_begin, pattern_end, last_matched, matching_end, filter, params, itermap, Engine::eString);
}

bool MatchingImplementation::string_left_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::left_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params, itermap, Engine::eString);
}

bool MatchingImplementation::tree_right_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_beg,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& last_matched,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::right_match(matching_start, string_beg, string_end, pattern_begin, pattern_end, last_matched, matching_end, filter, params, itermap, Engine::eAxialTree);
}

bool MatchingImplementation::tree_left_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::left_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params, itermap, Engine::eAxialTree);
}

bool MatchingImplementation::mstree_left_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::left_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params, itermap, Engine::eMScaleAxialTree);
}

bool MatchingImplementation::mltree_left_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_begin,
    core::AxialTree::const_iterator string_end,
    PatternString::const_reverse_iterator pattern_rbegin,
    PatternString::const_reverse_iterator pattern_rend,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::left_match(matching_start, string_begin, string_end, pattern_rbegin, pattern_rend, matching_end, filter, params, itermap, Engine::eMLevelAxialTree);
}

bool MatchingImplementation::mstree_right_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_beg,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& last_matched,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::right_match(matching_start, string_beg, string_end, pattern_begin, pattern_end, last_matched, matching_end, filter, params, itermap, Engine::eMScaleAxialTree);
}

bool MatchingImplementation::mltree_right_match(
    core::AxialTree::const_iterator matching_start,
    core::AxialTree::const_iterator string_beg,
    core::AxialTree::const_iterator string_end,
    PatternString::const_iterator pattern_begin,
    PatternString::const_iterator pattern_end,
    core::AxialTree::const_iterator& last_matched,
    core::AxialTree::const_iterator& matching_end,
    const core::ConsiderFilterPtr filter,
    ArgList& params,
    core::AxialTree::IteratorMap* itermap)
{
    return Engine::right_match(matching_start, string_beg, string_end, pattern_begin, pattern_end, last_matched, matching_end, filter, params, itermap, Engine::eMLevelAxialTree);
}

} // namespace lpy::python
