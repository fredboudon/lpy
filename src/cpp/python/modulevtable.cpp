#include "modulevtable.h"
#include "lsyscontext.h"
#include "../core/tracker.h"


/*---------------------------------------------------------------------------*/

namespace lpy::python {

/*---------------------------------------------------------------------------*/


BaseModuleProperty::BaseModuleProperty(const std::string& _name): 
	  TOOLS(RefCountObject)(), name(_name) { IncTracker(ModuleProperty) }

BaseModuleProperty::~BaseModuleProperty() { DecTracker(ModuleProperty) }

/*---------------------------------------------------------------------------*/

void ModuleVTable::ensure(core::ModuleClass& owner)
{
    if (owner.contextAttributes()) return;
    auto attributes = std::make_shared<ModuleVTable>(owner.shared_from_this());
    LsysContext::current()->setModuleAttributes(owner.shared_from_this(), std::move(attributes));
}

ModuleVTable::ModuleVTable(const core::ModuleClassPtr& owner) : owner_(owner)
{
    IncTracker(ModuleVTable)
}

ModuleVTable::~ModuleVTable() { DecTracker(ModuleVTable) }

ModulePropertyPtr ModuleVTable::getProperty(const std::string& name) const
{
    const auto found = properties_.find(name);
    return found == properties_.end() ? ModulePropertyPtr{} : found->second;
}

void ModuleVTable::setProperty(ModulePropertyPtr prop)
{
    if (!prop || prop->name.empty()) LsysError("Invalid property");
    else properties_[prop->name] = prop;
}

bool ModuleVTable::removeProperty(const std::string& name)
{
    return properties_.erase(name) != 0;
}

void ModuleVTable::activate()
{
    if (auto owner = owner_.lock()) owner->setContextAttributes(shared_from_this());
}

void ModuleVTable::desactivate()
{
    if (auto owner = owner_.lock(); owner && owner->contextAttributes().get() == this)
        owner->setContextAttributes({});
}

} // namespace lpy::python
