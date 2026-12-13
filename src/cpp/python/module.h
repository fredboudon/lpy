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

#include "error.h"
#include "../core/consider.h"
#include <vector>
#include <boost/container/small_vector.hpp>
#include <plantgl/python/boost_python.h>
#include <plantgl/tool/util_string.h>

#include "../core/module.h"
#include <plantgl/algo/modelling/turtle.h>
#include "argcollector.h"

namespace lpy::python {

/*---------------------------------------------------------------------------*/
using core::Module;

/*---------------------------------------------------------------------------*/

class ParamModule;

void initializeModuleClasses();
void clearModuleClasses();
void interpretTreeModule(core::ParamModule& module, PGL::Turtle& turtle);
void interpretModule(const core::ModuleClass& type, ParamModule& module, PGL::Turtle& turtle);
LPY_PYTHON_API extern boost::python::object getFunctionRepr();

template<class Parameter>
using ModuleParameterList = std::conditional_t<std::is_same_v<Parameter, boost::python::object>,
    boost::container::small_vector<Parameter, 1>, std::vector<Parameter>>;

LPY_PYTHON_API std::string formatField(const core::ParamModule&, std::size_t, const core::render::TextFormat&, bool);
extern LPY_PYTHON_API const core::render::TurtleAdapter pythonTurtleAdapter;
} // namespace lpy::python

namespace lpy::core {
template<> struct ArgumentPresentation<python::ModuleParameterList<boost::python::object>> {
    static LPY_PYTHON_API const render::TurtleAdapter* const turtle;
    static constexpr auto format = &python::formatField;
};

template<> struct ArgumentConversion<python::ModuleParameterList<boost::python::object>> {
    static LPY_PYTHON_API bool toNativeValue(const ParamModule&, std::size_t, const std::type_info&, void*);
    static constexpr auto convert = &toNativeValue;
};
}

namespace lpy::python {

template<class Parameter>
class AbstractParamModule : public core::ParamModuleWithArguments<Parameter, ModuleParameterList<Parameter>> {
    using Storage = core::ParamModuleWithArguments<Parameter, ModuleParameterList<Parameter>>;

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

    void setPyArgs(const boost::python::list& values)
    {
        ParameterList args;
        const auto count = bp::len(values);
        args.reserve(count);
        for (Py_ssize_t i = 0; i < count; ++i)
            args.push_back(bp::extract<ParameterType>(values[i])());
        __args().swap(args);
    }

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

    std::string str() const override {
        return this->format([&](std::size_t i) { return boost::python::extract<std::string>(boost::python::str(getAt(i)))(); });
    }

    std::string repr() const override {
        return this->format([&](std::size_t i) { return boost::python::extract<std::string>(getFunctionRepr()(getAt(i)))(); });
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

    ParameterType getParameter(const std::string& name) const {
        return getAt(getValidParameterPosition(name));
    }

    void setParameter(const std::string& name, const ParameterType& value) {
        setAt(getValidParameterPosition(name), value);
    }

    void getNamedParameters(boost::python::dict& parameters, size_t fromIndex = 0) const {
        this->forEachNamedParameter([&](const std::string& name, const ParameterType& value) {
            parameters[boost::python::object(name)] = value;
        }, fromIndex);
    }

protected:
    size_t getValidParameterPosition(const std::string& name) const {
        try {
            return Storage::getValidParameterPosition(name);
        }
        catch (const std::logic_error& error) {
            LsysError(error.what());
            throw;
        }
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

};

/*---------------------------------------------------------------------------*/

class PatternModule;

/*---------------------------------------------------------------------------*/

class LPY_PYTHON_API ParamModule : public AbstractParamModule<boost::python::object> {
public:
  friend class ParametricProduction;

  typedef boost::python::object Parameter;
  typedef AbstractParamModule<Parameter> BaseType;

  ParamModule(const std::string& name);
  ParamModule(const ParamModule& name);
  explicit ParamModule(const core::ParamModule& module) : BaseType(module) {}
  ParamModule(size_t classid);
  ParamModule(size_t classid, const std::string& args);

  ParamModule(boost::python::tuple t);
  ParamModule(boost::python::list t);

  ParamModule(const std::string& name,
			  const boost::python::list& args);
  ParamModule(size_t classid,
              const boost::python::list& args);

  ParamModule(const core::ModuleClassPtr m,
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

  inline void interpret(PGL::Turtle& t) { python::interpretModule(*getClass(), *this, t); }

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


} // namespace lpy::python

/*---------------------------------------------------------------------------*/
#endif
