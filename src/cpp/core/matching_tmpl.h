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

#pragma once

#include "axialtree_manip.h"

LPY_BEGIN_NAMESPACE
namespace core::matching {

template<class Iterator,class RPIterator, class IteratorMap>
struct GetFather {
public:
	template<class Filter>
	static Iterator next(Iterator pos, RPIterator,
							    Iterator string_begin, Iterator string_end,
                                const Filter& filter, IteratorMap* iteratormap = nullptr) {
		return parent(pos, string_begin, string_end, filter, iteratormap);
	}
};

template<class Iterator,class RPIterator, class IteratorMap>
struct GetScalePredecessor {
public:
	template<class Filter>
	static Iterator next(Iterator pos, RPIterator pattern,
		                        Iterator string_begin, Iterator string_end,
                                const Filter& filter, IteratorMap* iteratormap = nullptr) {
		return predecessor_at_scale(pos, pattern->scale(), string_begin, string_end, filter, iteratormap);
	}
};

template<class Iterator,class RPIterator, class IteratorMap>
struct GetLevelPredecessor {
public:
	template<class Filter>
	static Iterator next(Iterator pos, RPIterator pattern,
		                        Iterator string_begin, Iterator string_end,
                                const Filter& filter, IteratorMap* iteratormap = nullptr) {
		return predecessor_at_level(pos, pattern->scale(), string_begin, string_end, filter, iteratormap);
	}
};

template<class Iterator,class PIterator, class IteratorMap>
struct StringNext {
public:
	template<class Filter>
	static Iterator next(Iterator pos, PIterator, Iterator,
                                const Filter&, IteratorMap* = nullptr) {
		return pos+1;
	}

};

template<class Iterator,class PIterator, class IteratorMap>
struct GetNext {
public:
	template<class Filter>
	static Iterator next(Iterator pos, PIterator, Iterator string_end,
                                const Filter& filter, IteratorMap* = nullptr) {
		return next_module(pos, string_end, false, filter);
	}
	template<class Filter>
	static Iterator initial_next(Iterator pos, PIterator, Iterator, Iterator string_end,
                                        const Filter& filter, IteratorMap* = nullptr) {
		return next_module(pos, string_end, true, filter);
	}
};

template<class Iterator,class PIterator, class IteratorMap>
struct StringPrevious {
public:
	template<class Filter>
	static Iterator next(Iterator pos, PIterator, Iterator string_begin, Iterator string_end,
                                const Filter&, IteratorMap* = nullptr) {
		if (pos == string_begin) return string_end;
		return pos-1;
	}
};

template<class Iterator,class PIterator, class IteratorMap>
struct GetPrevious {
public:
	template<class Filter>
	static Iterator next(Iterator pos, PIterator, Iterator string_begin, Iterator string_end,
                                const Filter& filter, IteratorMap* = nullptr) {
		return previous_module(pos,string_begin,string_end,false,filter);
	}
};

template<class Iterator,class PIterator, class IteratorMap>
struct GetScaleSuccessor {
public:
	template<class Filter>
	static Iterator next(Iterator pos, PIterator pattern, Iterator string_end,
                                const Filter& filter, IteratorMap* = nullptr) {
		return next_module_at_scale(pos,pattern->scale(),string_end, false, -1, filter);

	}

	template<class Filter>
	static Iterator initial_next(Iterator pos, PIterator pattern, Iterator last_matched, Iterator string_end,
                                        const Filter& filter, IteratorMap* = nullptr) {
		return next_module_at_scale(pos,pattern->scale(),string_end, true, last_matched->scale(), filter);
	}
};

template<class Iterator, class PIterator, class IteratorMap>
struct GetLevelSuccessor {
public:
	template<class Filter>
	static Iterator next(Iterator pos, PIterator pattern, Iterator string_end,
                                const Filter& filter, IteratorMap* = nullptr) {
		return next_module_at_level(pos, pattern->scale(), string_end, false, filter);
	}
	template<class Filter>
	static Iterator initial_next(Iterator pos, PIterator pattern, Iterator, Iterator string_end,
                                        const Filter& filter, IteratorMap* = nullptr) {
		return next_module_at_level(pos, pattern->scale(), string_end, true, filter);
	}
};

/*---------------------------------------------------------------------------*/

} // namespace core::matching
LPY_END_NAMESPACE
