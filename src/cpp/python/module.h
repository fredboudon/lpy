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

#ifndef __LSYS_MODULES_H__
#define __LSYS_MODULES_H__

#include "../error.h"
#include "../core/module.h"
#include <vector>
#include <plantgl/python/boost_python.h>
#include <plantgl/tool/util_string.h>

#include "../moduleclass.h"
#include "../argcollector.h"

LPY_BEGIN_NAMESPACE

/*---------------------------------------------------------------------------*/
class ConsiderFilter;
typedef RCPtr<ConsiderFilter> ConsiderFilterPtr;

namespace python {

struct ModuleTraits {
    using Identity = ModuleClassPtr;
    static const std::string& name(const Identity& type) { return type->name; }
    static bool same(const Identity& lhs, const Identity& rhs) { return lhs == rhs; }

    static bool is(const Identity& type, core::ModuleKind kind) {
        switch (kind) {
        case core::ModuleKind::Symbol: return false;
        case core::ModuleKind::LeftBracket: return type == ModuleClass::LeftBracket;
        case core::ModuleKind::RightBracket: return type == ModuleClass::RightBracket;
        case core::ModuleKind::ExactRightBracket: return type == ModuleClass::ExactRightBracket;
        case core::ModuleKind::Request:
            return type == ModuleClass::QueryPosition || type == ModuleClass::QueryHeading ||
                   type == ModuleClass::QueryUp || type == ModuleClass::QueryLeft ||
                   type == ModuleClass::QueryRigth || type == ModuleClass::QueryFrame;
        case core::ModuleKind::Cut: return type == ModuleClass::Cut;
        case core::ModuleKind::None: return type == ModuleClass::None;
        case core::ModuleKind::Star: return type == ModuleClass::Star;
        case core::ModuleKind::Repetition: return type == ModuleClass::RepExp;
        case core::ModuleKind::Alternative: return type == ModuleClass::Or;
        case core::ModuleKind::IteratorCapture: return type == ModuleClass::GetIterator;
        case core::ModuleKind::ModuleCapture: return type == ModuleClass::GetModule;
        }
        return false;
    }
};

} // namespace python

class LPY_API Module : public core::Module<python::ModuleTraits> {
    using Base = core::Module<python::ModuleTraits>;
public:
  friend class MatchingEngine;
  friend class MatchingEngineImplementation;

  Module();
  Module(const std::string& c);
  Module(size_t classid);
  Module(const ModuleClassPtr m);
  Module(const Module&);
  virtual ~Module();

  void setName(const std::string& name) { setIdentity(ModuleClassTable::get().getClass(name)); }
  ModuleClassPtr getClass() const { lpyassert(identity() != NULL); return identity(); }
  size_t getClassId() const { return getClass()->getId(); }
  bool isinstance(const ModuleClassPtr& mclass) const { return identity()->issubclass(mclass); }

  virtual std::string str() const;
  const char* c_str() const { return str().c_str(); }
  virtual std::string repr() const;
  bool operator==(const Module& other) const { return sameName(other); }
  bool operator!=(const Module& other) const { return !(*this == other); }

  bool isConsidered(const ConsiderFilterPtr filter) const;
  bool isIgnored(const ConsiderFilterPtr filter) const;
  int scale() const { return identity()->getScale(); }

protected:
  void setClass(size_t cid) { setIdentity(ModuleClassTable::get().find(cid)); }
};

/*---------------------------------------------------------------------------*/

LPY_API extern boost::python::object getFunctionRepr();

template<class Parameter>
class AbstractParamModule : public core::AbstractParamModule<Parameter, Module> {
    using Storage = core::AbstractParamModule<Parameter, Module>;

protected:
    using Storage::__args;
    using Storage::__constargs;

public:
    using Storage::Storage;
    using BaseType = AbstractParamModule;
    using typename Storage::ParameterType;
    using typename Storage::ParameterList;
    using iterator = typename ParameterList::iterator;
    using const_iterator = typename ParameterList::const_iterator;
    using reverse_iterator = typename ParameterList::reverse_iterator;
    using const_reverse_iterator = typename ParameterList::const_reverse_iterator;
    using Storage::getAt;
    using Storage::setAt;
    using Storage::delAt;
    using Storage::delSlice;
    using Storage::size;
    using Storage::empty;
    using Storage::name;
    using Storage::getClass;

	inline boost::python::list getPyArgs() const
	{ return toPyList(__constargs()); }

	inline void setPyArgs(const boost::python::list& l)
	{ __args() = toParameterList(l); }

    inline ParameterType getItemAt(int i) const
	{ return getAt(getValidIndex(i));  }

    inline void setItemAt(int i, const ParameterType& value)
	{ setAt(getValidIndex(i),value);  }

    inline void delItemAt(int i)
	{ delAt(getValidIndex(i));  }

	boost::python::list getSlice(size_t i, size_t j) const {
		lpyassert( i <= j && j <= size() );
		boost::python::list res;
		for(const_iterator it = __constargs().begin()+i;
			it != __constargs().begin()+j; ++it) res.append(*it);
		return res;
	}

    inline boost::python::list getSliceItemAt(int i, int j) const
	{ size_t ri, rj; getValidIndices(i,j,ri,rj) ; return getSlice(ri,rj);  }

    inline void delSliceItemAt(int i, int j)
	{ size_t ri, rj; getValidIndices(i,j,ri,rj) ; return delSlice(ri,rj);  }

	virtual std::string str() const {
		std::string st = name();
		if(!empty())st +='('+strArg()+')';
		return st;
	}

    virtual std::string repr() const {
		std::string st = name();
		if(!empty())st +='('+reprArg()+')';
		return st;
	}

	inline boost::python::tuple toTuple() const {
		boost::python::tuple res(name());
		res += boost::python::tuple(toPyList(__constargs()));
		return res;
	}

	std::string strArg() const
	{
	  boost::python::str res(",");
	  boost::python::list argstr;
	  for (const_iterator it = __constargs().begin(); it != __constargs().end(); ++it)
			argstr.append(boost::python::str(*it));
      return boost::python::extract<std::string>(res.join(argstr));
    }

    std::string reprArg() const
	{
	  boost::python::str res(",");
	  boost::python::list argstr;
      boost::python::object repr = getFunctionRepr();
	  for (const_iterator it = __constargs().begin(); it != __constargs().end(); ++it)
			argstr.append(repr(*it));
      return boost::python::extract<std::string>(res.join(argstr));
    }

    inline std::vector<std::string> getParameterNames() const
    { return getClass()->getParameterNames(); }

	inline size_t getNamedParameterNb() const
    { return getClass()->getNamedParameterNb(); }

    inline size_t getParameterPosition(const std::string& pname) const
    {
        int firstnamedparameter = std::max<int>(0,size() - getNamedParameterNb());
        return firstnamedparameter + getClass()->getParameterPosition(pname);
    }

    inline bool hasParameter(const std::string& pname) const
    { return getClass()->hasParameter(pname); }

    inline ParameterType getParameter(const std::string& pname) const
	{ return getAt(getValidParameterPosition(pname)); }

    inline void setParameter(const std::string& pname, const ParameterType& value)
	{ return setAt(getValidParameterPosition(pname),value); }

	void getNamedParameters(boost::python::dict& parameters, size_t fromIndex = 0) const
	{
        int firstnamedparameter = std::max<int>(0,size() - getNamedParameterNb());
		const ParameterNameDict& pnames = getClass()->getParameterNameDict();
		for(ParameterNameDict::const_iterator itp = pnames.begin(); itp != pnames.end(); ++itp){
			if(itp->second >= fromIndex) {
				parameters[boost::python::object(itp->first)] = getAt(firstnamedparameter+itp->second);
			}
		}
	}

protected:
     inline size_t getValidParameterPosition(const std::string& pname) const
	 {
		size_t pos = getParameterPosition(pname);
		if (pos == ModuleClass::NOPOS) LsysError("Invalid parameter name '"+pname+"' for module '"+name()+"'.");
		if (pos >= size()) LsysError("Inexisting value for parameter '"+pname+" '("+TOOLS(number)(pos)+") for module '"+name()+"'.");
		return pos;
	 }

	 inline size_t getValidIndex(int i) const {
		size_t s = size();
		if( i < 0 ) i += s;
		if (i < 0  || i >= s) throw PythonExc_IndexError("index out of range");
		return (size_t)i;
	 }

	 inline void getValidIndices(int i, int j, size_t& resi, size_t& resj) const {
		size_t s = size();
		if( i < 0 ) i += s;
		if( j < 0 ) j += s;
	    if( j > s ) j = s;
		if (i < 0  || i >= s || j < i) throw PythonExc_IndexError("index out of range");
		resi =(size_t)i;
		resj =(size_t)j;
	 }

  static inline boost::python::list toPyList(const ParameterList& pl) {
	boost::python::list result;
	for(const_iterator it = pl.begin(); it != pl.end(); ++it)
      result.append(*it);
    return result;
  }

  static inline ParameterList toParameterList(const boost::python::object& t){
	ParameterList result;
	bp::object iter_obj = bp::object( bp::handle<>( PyObject_GetIter( t.ptr() ) ) );
	try {  while( 1 ) result.push_back(bp::extract<ParameterType>(iter_obj.attr( "next" )())()); }
    catch( bp::error_already_set ){ PyErr_Clear(); }
   return result;
 }

};

/*---------------------------------------------------------------------------*/

class PatternModule;

/*---------------------------------------------------------------------------*/

class LPY_API ParamModule : public AbstractParamModule<boost::python::object> {
public:
  friend class ParametricProduction;

  typedef boost::python::object Parameter;
  typedef AbstractParamModule<Parameter> BaseType;

  ParamModule(const std::string& name);
  ParamModule(const ParamModule& name);
  ParamModule(size_t classid);
  ParamModule(size_t classid, const std::string& args);

  ParamModule(boost::python::tuple t);
  ParamModule(boost::python::list t);

  ParamModule(const std::string& name,
			  const boost::python::list& args);
  ParamModule(size_t classid,
              const boost::python::list& args);

  ParamModule(const ModuleClassPtr m,
              const boost::python::tuple& args);

  ParamModule(const std::string& name,
			  const boost::python::object& args);

  ParamModule(const std::string& name,
			  const boost::python::object&,
			  const boost::python::object&);
  ParamModule(const std::string& name,
			  const boost::python::object&,
			  const boost::python::object&,
			  const boost::python::object&);

  ParamModule(const std::string& name,
			  const boost::python::object&,
			  const boost::python::object&,
			  const boost::python::object&,
			  const boost::python::object&);

  ParamModule(const std::string& name,
			  const boost::python::object&,
			  const boost::python::object&,
			  const boost::python::object&,
			  const boost::python::object&,
			  const boost::python::object&);

  virtual ~ParamModule();

  int  _getInt(int)   const;
  real_t _getReal(int) const;
  bool _getBool(int) const;
  std::string _getString(int) const;

  template<class T>
  T _get(int i) const { return boost::python::extract<T>(getAt(i))(); }

  template<class T>
  bool _check(int i) const { return boost::python::extract<T>(getAt(i)).check(); }


  virtual void _setValues(real_t,real_t,real_t) ;
  inline void _setValues(const TOOLS(Vector3)& v) { _setValues(v.x(),v.y(),v.z()); }
  virtual void _setFrameValues(const TOOLS(Vector3)& p, const TOOLS(Vector3)& h, const TOOLS(Vector3)& u, const TOOLS(Vector3)& l) ;

  bool match(const PatternModule&m) const;
  bool match(const PatternModule&m, ArgList&) const;
  bool match(const std::string&, size_t nbargs) const;

  inline void interpret(PGL::Turtle& t) { getClass()->interpret(*this,t); }

  inline bool operator==(const ParamModule& other) const
  { return BaseType::operator==(other); }
  inline bool operator==(const std::string& other) const
  { return other == name();}

  inline bool operator!=(const ParamModule& other) const { return !operator==(other); }
  inline bool operator!=(const std::string& other) const
  { return other != name();}

  void appendArgumentList(const boost::python::object& arglist) ;


protected:
  ParamModule();

};

/*---------------------------------------------------------------------------*/

inline bool is_lower_scale(int scale1, int scale2) { return scale1 < scale2; }
inline bool is_eq_scale(int scale1, int scale2)    { return scale1 == scale2; }
inline bool is_neq_scale(int scale1, int scale2)    { return scale1 != scale2; }
inline bool is_upper_scale(int scale1, int scale2) { return scale1 > scale2; }
inline int up_scale(int scale1) { return scale1 + 1; }
inline int down_scale(int scale1) { return scale1 - 1; }
// See Also ModuleClass::DEFAULT_SCALE

/*---------------------------------------------------------------------------*/


LPY_END_NAMESPACE

/*---------------------------------------------------------------------------*/
#endif

#include "../consider.h"
