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


#include "moduleclass.h"
#include "lsyscontext.h"
#include "tracker.h"
#include <plantgl/tool/util_string.h>
#include <algorithm>
#include <iostream>

LPY_BEGIN_NAMESPACE

/*---------------------------------------------------------------------------*/

ModuleClassTable& ModuleClassTable::get() {
	if (!ModuleClassTable::__INSTANCE){
		ModuleClassTable::__INSTANCE = new ModuleClassTable();
	}
	return *__INSTANCE;
}

ModuleClassTable * ModuleClassTable::__INSTANCE = NULL;

/*
Update 04/20: No garbage collector is needed as cleanLpy is registered with Py_AtExit and call cleanModuleClasses.
class ModuleClassTableGarbageCollector
{
public:
	ModuleClassTableGarbageCollector() {}
	~ModuleClassTableGarbageCollector() {
		// std::cerr  << "module classes garbage collector" << std::endl;
		if (ModuleClassTable::__INSTANCE)
			ModuleClassTable::clearModuleClasses();
	}
protected:
	static ModuleClassTableGarbageCollector __INSTANCE;
};

ModuleClassTableGarbageCollector ModuleClassTableGarbageCollector::__INSTANCE;
*/

void ModuleClassTable::clearModuleClasses()
{
	ModuleClass::clearPredefinedClasses();

	if (ModuleClassTable::__INSTANCE) {
			delete ModuleClassTable::__INSTANCE;
			ModuleClassTable::__INSTANCE = NULL;
	}
}

/*---------------------------------------------------------------------------*/

size_t ModuleClass::MAXID(0);
int ModuleClass::DEFAULT_SCALE = core::ModuleClass::DEFAULT_SCALE;

/*---------------------------------------------------------------------------*/

ModuleClass::ModuleClass(const std::string& _name):
core::ModuleClass(_name, MAXID) {MAXID++; IncTracker(ModuleClass) }

ModuleClass::ModuleClass(const std::string& _name, const std::string& alias):
core::ModuleClass(_name, MAXID) {
	MAXID++;
	aliases.push_back(alias);
	IncTracker(ModuleClass)
}

ModuleClass::~ModuleClass()
{
	// std::cerr << "Delete module class '" << name << "' with id " << id << " ... done." << std::endl;
	if(ModuleClassTable::__INSTANCE)
		ModuleClassTable::__INSTANCE->remove(this);
	if (getId() == MAXID-1) --MAXID;
	DecTracker(ModuleClass)
}


void ModuleClass::interpret(ParamModule& m, PGL::Turtle& t) {
}


void ModuleClass::activate(bool value)
{
	setActive(value);
    if (!value) {
		if(__vtable)__vtable->desactivate();
    }
	else {
		if (!ModuleClassTable::get().isDeclared(this))
			ModuleClassTable::get().declare(this);
    }
}

void ModuleClass::create_vtable()
{
	__vtable = new ModuleVTable(this);
}

void ModuleClass::setProperty(ModulePropertyPtr prop)
{
	if(!__vtable)create_vtable();
	__vtable->setProperty(prop);
}

bool ModuleClass::removeProperty(const std::string& name)
{
	if(__vtable)return __vtable->removeProperty(name);
	else return false;
}

void ModuleClass::setBases(const ModuleClassList& bases)
{
	if(!__vtable)create_vtable();
	__vtable->setBases(bases);
}

ModuleClassList ModuleClass::getBases() const
{
	if(!__vtable) return ModuleClassList();
	else return __vtable->getBases();
}



void ModuleClass::setScale(int scale)
{
	if(!__vtable)create_vtable();
	__vtable->scale = scale;
}

/*---------------------------------------------------------------------------*/

/*---------------------------------------------------------------------------*/

ModuleClassTable::ModuleClassTable():
mandatory_declaration(false)
{
	IncTracker(ModuleClassTable)
	registerPredefinedModule();
}

ModuleClassTable::~ModuleClassTable()
{
	clear();
	ModuleClassTable::__INSTANCE = NULL;
	DecTracker(ModuleClassTable)
}

void
ModuleClassTable::reset()
{
	clear();
	registerPredefinedModule();
}

/*---------------------------------------------------------------------------*/

void
ModuleClassTable::registerPredefinedModule()
{
	for(ModuleClassList::const_iterator it = ModuleClass::getPredefinedClasses().begin();
		it != ModuleClass::getPredefinedClasses().end(); ++it)
		declare(it->get());
}


/*---------------------------------------------------------------------------*/

ModuleClassPtr ModuleClassTable::declare(const std::string& name)
{
    if (auto* existing = findRegistered(name)) {
        if (existing->isActive()) LsysWarning("Redeclaration of module '" + name + "'.");
        else existing->activate();
        return existing;
    }

    ModuleClassPtr type = new ModuleClass(name);
    registerClass(type.get());
    return type;
}

bool ModuleClassTable::declare(ModuleClass* type)
{
    if (registerClass(type)) return true;
    LsysWarning("Redeclaration of predefined module '" + type->name + "'.");
    return false;
}

bool ModuleClassTable::isDeclared(const ModuleClass* type) const
{
    return Registry::isDeclared(type);
}

ModuleClassPtr ModuleClassTable::alias(const std::string& aliasName, const std::string& name)
{
    auto* type = findRegistered(name);
    if (!type) {
        LsysError("Undefined module '" + name + "' for alias.");
        return {};
    }
    if (!type->isActive()) {
        LsysError("Inactive module '" + name + "' for alias.");
        return {};
    }
    if (addAlias(aliasName, type)) return type;
    if (aliasName == name) LsysWarning("Redeclaration of alias '" + aliasName + "'.");
    else LsysError("Redeclaration of alias '" + aliasName + "' as '" + name +
                   "' (previously '" + findRegistered(aliasName)->name + "').");
    return type;
}

void ModuleClassTable::alias(const std::string& aliasName, ModuleClassPtr type)
{
    if (!type->isActive()) {
        LsysError("Inactive module '" + type->name + "' for alias.");
        return;
    }
    if (!addAlias(aliasName, type.get()))
        LsysError("Redeclaration of alias '" + aliasName + "' as '" + type->name +
                  "' (previously '" + findRegistered(aliasName)->name + "').");
}

ModuleClassPtr ModuleClassTable::getClass(const std::string& name)
{
    if (auto* type = Registry::find(name)) return type;
    if (mandatory_declaration) {
        LsysError("Undefined module '" + name + "'.");
        return {};
    }
    return declare(name);
}

ModuleClassPtr ModuleClassTable::find(const std::string& name) const
{
    return Registry::find(name);
}

ModuleClassPtr ModuleClassTable::find(size_t id) const
{
    if (auto* type = Registry::find(id)) return type;
    LsysError("Undefined module with id " + TOOLS(number)(id) + ".");
    return {};
}

ModuleClassList ModuleClassTable::getClasses() const
{
    const auto classes = Registry::getClasses();
    return {classes.begin(), classes.end()};
}

std::vector<std::string> ModuleClassTable::getNames() const { return Registry::getNames(); }

bool ModuleClassTable::remove(const std::string& name) { return Registry::remove(name); }
bool ModuleClassTable::remove(const ModuleClass* type) { return Registry::remove(type); }

ModuleClassPtr ModuleClassTable::parse(std::string::const_iterator begin, std::string::const_iterator end,
                                      size_t& length)
{
    if (auto* type = findPrefix(begin, end, length)) return type;
    if (mandatory_declaration || begin == end) return {};

    auto type = declare(*begin);
    LsysContext::currentContext()->declare(type);
    length = 1;
    return type;
}

/*---------------------------------------------------------------------------*/

LPY_END_NAMESPACE
