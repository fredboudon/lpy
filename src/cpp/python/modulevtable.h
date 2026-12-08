#ifndef __module_vtable_h__
#define __module_vtable_h__

#include "../core/moduleclass.h"

#include "error.h"
#include <plantgl/tool/util_hashmap.h>
#include <plantgl/tool/util_hashset.h>
#include <plantgl/tool/rcobject.h>
#include <boost/python.hpp>
#include <vector>

/*---------------------------------------------------------------------------*/

namespace lpy::python {

/*---------------------------------------------------------------------------*/


class LPY_API BaseModuleProperty : public TOOLS(RefCountObject) {
public:
	BaseModuleProperty(const std::string& _name);
	virtual ~BaseModuleProperty();
	virtual bool isPythonProperty() const { return false; }
	std::string name;
};

typedef RCPtr<BaseModuleProperty> ModulePropertyPtr;

template<class Type>
class LPY_API ModuleProperty : public BaseModuleProperty {
public:
	typedef Type element_type;

	ModuleProperty(const std::string& name, element_type _value) : 
		BaseModuleProperty(name), value(_value) {}

    element_type value;
  
};

class LPY_API ModulePyProperty : public ModuleProperty<boost::python::object> {
public:
	ModulePyProperty(const std::string& name, boost::python::object _value) : 
		ModuleProperty< boost::python::object > ( name, _value) {}

	virtual bool isPythonProperty() const { return true; }
};

typedef RCPtr<ModulePyProperty> ModulePyPropertyPtr;

/*---------------------------------------------------------------------------*/

using core::ModuleClass;
using core::ModuleClassPtr;
using core::ModuleClassList;

class LPY_API ModuleVTable : public core::ModuleClassAttributes,
                              public std::enable_shared_from_this<ModuleVTable> {
public:
    static void ensure(ModuleClass& owner);

    explicit ModuleVTable(const ModuleClassPtr& owner);
    ~ModuleVTable();

    ModulePropertyPtr getProperty(const std::string& name) const;
    void setProperty(ModulePropertyPtr prop);
    bool removeProperty(const std::string& name);

    void activate();
    void desactivate();

private:
    pgl_hash_map_string<ModulePropertyPtr> properties_;
    std::weak_ptr<ModuleClass> owner_;
};

using ModuleVTablePtr = std::shared_ptr<ModuleVTable>;
using ModuleVTableList = std::vector<ModuleVTablePtr>;

/*---------------------------------------------------------------------------*/

} // namespace lpy::python

/*---------------------------------------------------------------------------*/

#endif
