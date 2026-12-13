// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#if __has_include("../../cpp/python/axialtree.h")
#include "../../cpp/python/axialtree.h"
#else
#include "../../lpy/python/axialtree.h"
#endif

#include "abstractlstring.h"

#include "matching.h"
#include "patternstring.h"

namespace lpy::python::legacy {

class AxialTree  : public core::AxialTree  {
public:
  typedef core::AxialTree BaseType;

  typedef BaseType::iterator iterator;
  typedef BaseType::const_iterator const_iterator;

  AxialTree();
  AxialTree(const core::AxialTree& tree) : BaseType(tree) { IncTracker(AxialTree) }
  AxialTree(const AxialTree&);
  AxialTree(const std::string&);
  AxialTree(const ParamModule&);
  AxialTree(const boost::python::list&);
  AxialTree(const boost::python::tuple&);
  AxialTree(const_iterator beg, const_iterator end);

  ~AxialTree();


	std::string repr() const;

    inline std::string str() const { return str_slice(const_begin(),const_end()); }
    inline const char * c_str() const { displayBuffer = str(); return displayBuffer.c_str(); }
	inline std::string str_slice(int beg, int end) const
	{ const_iterator begit, endit; getValidIterators(beg,end,begit,endit); return str_slice(begit,endit); }

	std::string str_slice(const_iterator beg, const_iterator end) const { return axialTreeString(beg, end); }

    using BaseType::find;

	inline const_iterator find(const PatternModule& pattern) const
	{ return find(pattern.name(),pattern.size(),const_begin(),const_end()); }

	inline const_iterator find(const PatternModule& pattern,
					    const_iterator start) const
	{ return find(pattern.name(),pattern.size(),start,const_end()); }

	inline const_iterator find(const PatternModule& pattern,
					    const_iterator start,
						const_iterator stop) const
	{ return find(pattern.name(),pattern.size(),start,stop); }

	inline const_iterator find(const PatternString& pattern) const
	{ return find(pattern,begin(),const_end()); }

	inline const_iterator find(const PatternString& pattern,
					    const_iterator start) const
	{ return find(pattern,start,const_end()); }

	const_iterator find(const PatternString& pattern,
					    const_iterator start,
						const_iterator stop) const;

	bool match(const PatternModule& pattern, const_iterator pos) const;

	inline bool match(const PatternString& pattern,
			   const_iterator  pos) const
   { AxialTree::const_iterator res; return match(pattern,pos,res); }

	inline bool match(const PatternString& pattern,
			   const_iterator  pos,
			   const_iterator& resultingpos) const
	{ ArgList params; return match(pattern,pos,resultingpos,params); }

	inline bool match(const PatternString& pattern,
			   const_iterator  pos,
			   const_iterator& resultingpos,
			   ArgList& params) const
    { AxialTree::const_iterator last_matched;  return match(pattern,pos,resultingpos,last_matched,params);  }

	bool match(const PatternString& pattern,
			   const_iterator  pos,
			   const_iterator& resultingpos,
			   const_iterator& last_matched,
			   ArgList& params,
               const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	bool reverse_match(const PatternString& pattern,
			   const_iterator  pos,
               const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	bool reverse_match(const PatternString& pattern,
			   const_iterator  pos,
			   const_iterator& resultingpos,
			   ArgList& params,
               const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	bool reverse_match(const PatternString& pattern,
			   const_iterator  pos,
			   const_iterator& resultingpos,
                const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	bool rightmatch(const PatternString& pattern,
					const_iterator pos,
                    const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	bool rightmatch(const PatternString& pattern,
					const_iterator pos,
					const_iterator& resultingpos,
                    const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	bool rightmatch(const PatternString& pattern,
					const_iterator pos,
					const_iterator& resultingpos,
					ArgList& params,
                    const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	bool rightmatch(const PatternString& pattern,
					const_iterator pos,
					const_iterator last_matched,
					const_iterator& resultingpos,
                    ArgList& params,
                    const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	bool leftmatch(const PatternString& pattern,
					const_iterator pos,
					const_iterator& resultingpos,
					ArgList& params,
                    const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	bool leftmatch(const PatternString& pattern,
					const_iterator pos,
					const_iterator& resultingpos,
                    const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	bool leftmatch(const PatternString& pattern,
					const_iterator pos,
                    const core::ConsiderFilterPtr filter = core::ConsiderFilterPtr()) const;

	const_iterator rightfind(const PatternString& pattern,
							 const_iterator start,
						     const_iterator stop) const;

	inline const_iterator rightfind(const PatternString& pattern,
							 const_iterator start) const
	{ return rightfind(pattern,start,const_end()); }

	inline const_iterator rightfind(const PatternString& pattern) const
	{ return rightfind(pattern,const_begin(),const_end()); }

	const_iterator leftfind(const PatternString& pattern,
							 const_iterator start,
						     const_iterator stop) const;

	inline const_iterator leftfind(const PatternString& pattern,
							 const_iterator start) const
	{ return leftfind(pattern,start,const_end()); }

	inline const_iterator leftfind(const PatternString& pattern) const
	{ return leftfind(pattern,const_begin(),const_end()); }

	AxialTree replace(const PatternModule&, const ParamModule&) const;
	AxialTree replace(const PatternModule&, const AxialTree&) const;
	AxialTree replace(const PatternString&, const AxialTree&) const;

private:
  mutable std::string displayBuffer;
};

inline AxialTree::AxialTree():
  BaseType()
{ IncTracker(AxialTree) }

inline AxialTree::AxialTree(const AxialTree& m):
  BaseType(m)
  { IncTracker(AxialTree) }

inline AxialTree::AxialTree(const std::string& source) : AxialTree(parseAxialTree(source)) {}
inline AxialTree::AxialTree(const boost::python::list& modules) : AxialTree(axialTreeFromList(modules)) {}
inline AxialTree::AxialTree(const ParamModule& module) : BaseType(module) { IncTracker(AxialTree) }
inline AxialTree::AxialTree(const boost::python::tuple& args) : AxialTree(ParamModule(args)) {}

inline AxialTree::AxialTree(const_iterator beg, const_iterator end):
  BaseType(beg,end)
{
	IncTracker(AxialTree)
}

inline AxialTree::~AxialTree()
{
	DecTracker(AxialTree)
}

inline bool AxialTree::match(const PatternModule& pattern, const_iterator pos) const {
    ArgList captures;
    return pos != end() && MatchingEngine::module_match(*pos, pattern, captures);
}

inline std::string AxialTree::repr() const{
  std::string str = "AxialTree(";
  for(ModuleList::const_iterator _it = const_begin();
	  _it != const_end(); _it++)
		 str += ParamModule(*_it).repr();
  str +=')';
  return str;
}

inline AxialTree::const_iterator
AxialTree::find(const PatternString& modules,
				const_iterator start,
				const_iterator stop) const
{
  return findPosition(start, stop, [&](auto pos) { return match(modules, pos); });
}

inline AxialTree AxialTree::replace(const PatternModule& pattern, const ParamModule& replacement) const {
    return replace(pattern, AxialTree(replacement));
}

inline AxialTree AxialTree::replace(const PatternModule& pattern, const AxialTree& replacement) const {
    return AxialTree(replaceMatches(replacement, [&](auto pos, auto& next) {
        next = std::next(pos);
        return match(pattern, pos);
    }));
}

inline AxialTree AxialTree::replace(const PatternString& pattern, const AxialTree& replacement) const {
    return AxialTree(replaceMatches(replacement, [&](auto pos, auto& next) { return match(pattern, pos, next); }));
}

inline bool AxialTree::match(const PatternString& pattern,
					  AxialTree::const_iterator it,
					  AxialTree::const_iterator& resultingpos,
					  AxialTree::const_iterator& last_matched,
					  ArgList& params,
                      const core::ConsiderFilterPtr filter) const
{
	return MatchingEngine::match(it,const_begin(),const_end(),pattern.const_begin(),pattern.const_end(),resultingpos,last_matched,filter, params);
}

inline bool AxialTree::reverse_match(const PatternString& pattern,
					          AxialTree::const_iterator it,
                              const core::ConsiderFilterPtr filter) const
{ AxialTree::const_iterator res; return reverse_match(pattern,it,res, filter); }

inline bool AxialTree::reverse_match(const PatternString& pattern,
					          AxialTree::const_iterator it,
					          AxialTree::const_iterator& resultingpos,
                              const core::ConsiderFilterPtr filter) const
{
  ArgList params;
  if (isEnd(it)) return false;
  return MatchingEngine::reverse_match(it,begin(),end(),pattern.const_rbegin(),pattern.const_rend(),resultingpos,filter,params);
}


inline bool AxialTree::reverse_match(const PatternString& pattern,
					  AxialTree::const_iterator it,
					  AxialTree::const_iterator& resultingpos,
					  ArgList& params,
                      const core::ConsiderFilterPtr filter) const
{
  if (isEnd(it)) return false;
  return MatchingEngine::reverse_match(it,begin(),end(),pattern.const_rbegin(),pattern.const_rend(),resultingpos,filter,params);
}

inline bool AxialTree::rightmatch(const PatternString& pattern,
						   AxialTree::const_iterator it,
                           const core::ConsiderFilterPtr filter) const
{ AxialTree::const_iterator res; return rightmatch(pattern,it,res,filter); }

inline bool AxialTree::rightmatch(const PatternString& pattern,
						   AxialTree::const_iterator it,
						   AxialTree::const_iterator& resultingpos,
                           const core::ConsiderFilterPtr filter) const{
  ArgList params;
  return rightmatch(pattern,it,resultingpos,params,filter);
}

inline bool AxialTree::rightmatch(const PatternString& pattern,
						   AxialTree::const_iterator it,
						   AxialTree::const_iterator& resultingpos,
						   ArgList& params,
                           const core::ConsiderFilterPtr filter) const{
  return rightmatch(pattern,it,it,resultingpos,params,filter);
}

inline bool AxialTree::rightmatch(const PatternString& pattern,
						   AxialTree::const_iterator it,
						   AxialTree::const_iterator last_matched,
						   AxialTree::const_iterator& resultingpos,
						   ArgList& params,
                           const core::ConsiderFilterPtr filter) const{
  if(pattern.empty())return true;
  return MatchingEngine::right_match(it,const_begin(),const_end(),pattern.const_begin(),pattern.const_end(),last_matched, resultingpos, filter, params);
}

inline AxialTree::const_iterator
AxialTree::rightfind(const PatternString& a,
				 const_iterator start,
				 const_iterator stop) const {
  if(a.empty())return start;
  return findPosition(start, stop, [&](auto pos) { return rightmatch(a, pos); });
}

inline bool AxialTree::leftmatch(const PatternString& pattern,
						  AxialTree::const_iterator it,
						  AxialTree::const_iterator& resultingpos,
						  ArgList& params,
                          const core::ConsiderFilterPtr filter) const{
  if(pattern.empty())return true;
  return MatchingEngine::left_match(it,const_begin(),const_end(),pattern.const_rbegin(),pattern.const_rend(),resultingpos,filter,params);
}

inline bool AxialTree::leftmatch(const PatternString& pattern,
						  AxialTree::const_iterator it,
						  AxialTree::const_iterator& resultingpos,
                          const core::ConsiderFilterPtr filter) const{

  if(pattern.empty())return true;
  ArgList params;
  return MatchingEngine::left_match(it,const_begin(),const_end(),pattern.const_rbegin(),pattern.const_rend(),resultingpos,filter,params);
}

inline bool AxialTree::leftmatch(const PatternString& a, AxialTree::const_iterator it,
                           const core::ConsiderFilterPtr filter) const
{ AxialTree::const_iterator res; return leftmatch(a,it,res,filter); }

inline AxialTree::const_iterator
AxialTree::leftfind(const PatternString& a,
					const_iterator start,
					const_iterator stop) const {
  if(a.empty())return stop;
  while (start < stop) {
      --stop;
      if (leftmatch(a, stop)) return stop;
  }
  return end();
}

} // namespace lpy::python::legacy
