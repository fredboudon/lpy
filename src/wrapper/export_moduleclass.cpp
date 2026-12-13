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

#include <plantgl/python/export_refcountptr.h>
#include <plantgl/python/export_list.h>
#include <plantgl/python/extract_list.h>

#include <plantgl/tool/util_string.h>
#include <plantgl/scenegraph/pgl_version.h>

#include "core/moduleclass.h"
#include "python/modulevtable.h"
#include "python/lpy_parser.h"

namespace lpy::python::wrapper {

using namespace boost::python;
#define bp boost::python





std::string mc_repr(core::ModuleClassPtr mc){
	std::string res = "ModuleClass('"+mc->name+"',"+TOOLS(number)(mc->getId());
	if (!mc->aliases.empty()){
		res+=",['" + mc->aliases[0];
		for(size_t i = 1; i < mc->aliases.size(); ++i)
			res+= "','"+mc->aliases[i];
		res += "']";
	}
	res += ")";
	return res;
}

boost::python::object py_modaliases(core::ModuleClass * m) {
	return make_list<std::vector<std::string> >(m->aliases)();
}

boost::python::object py_modclasses(core::ModuleClassTable * m) {
	return make_list<std::vector<core::ModuleClassPtr> >(m->getClasses())();
}

boost::python::object py_modnames(core::ModuleClassTable * m) {
	return make_list<std::vector<std::string> >(m->getNames())();
}

boost::python::object py_predefinedclasses() {
	return make_list<core::ModuleClassList>(core::ModuleClass::getPredefinedClasses())();
}

core::ModuleClass::eCategory py_get_category(core::ModuleClass * mod)
{
	if(mod->isPredefined()) return mod->getCategory();
	else return core::ModuleClass::eUserDefined;
}

boost::python::object py_getParameterNames(const core::ModuleClass * mod) {
	return make_list(mod->getParameterNames())();
}

void py_setParameterNames(core::ModuleClass * mod, boost::python::object names) {
	mod->setParameterNames(extract_vec<std::string>(names)());
}


core::ModuleClassPtr py_getMClass(const std::string& name) {
	return core::ModuleClassTable::get().find(name);
}

boost::python::object py_getBases(const core::ModuleClass * mod) {
	return make_list(mod->getBases())();
}

void py_setBases(core::ModuleClass * mod, boost::python::object bases) {
	ModuleVTable::ensure(*mod);
	mod->setBases(extract_vec<core::ModuleClassPtr>(bases)());
}


void py_setScale(core::ModuleClass& type, int scale)
{
    ModuleVTable::ensure(type);
    type.setScale(scale);
}

void export_ModuleClass(){


	class_<core::ModuleClass,core::ModuleClassPtr,boost::noncopyable>
	("ModuleClass", no_init)
	.add_property("name",make_getter(&core::ModuleClass::name))
	.add_property("id",&core::ModuleClass::getId)
	.add_property("aliases",&py_modaliases)
	.add_property("documentation",&core::ModuleClass::getDocumentation)
	.def("__repr__",&mc_repr)
	.def("getReferenceCount",+[](const core::ModuleClass& type) { return type.weak_from_this().use_count(); })
	.def("isPredefined",&core::ModuleClass::isPredefined)
	.add_static_property("predefinedClasses",py_predefinedclasses)
	.add_property("scale",&core::ModuleClass::getScale,&py_setScale)
	.add_property("category",&core::ModuleClass::getScale,&py_setScale)
	.add_property("bases",&py_getBases,&py_setBases)
	.add_property("parameterNames",&py_getParameterNames,&py_setParameterNames)
	.def("getParameterPosition",&core::ModuleClass::getParameterPosition)
	.def("hasParameter",&core::ModuleClass::hasParameter)
	.def("get",&py_getMClass,args("name"),"Get a module class from the name of the module")
	.staticmethod("get")
	.def("issubclass",&core::ModuleClass::issubclass)
    .def("getNamedParameterNb",&core::ModuleClass::getNamedParameterNb)
    .add_static_property("DEFAULT_SCALE",make_getter(&core::ModuleClass::DEFAULT_SCALE))
	;

	enum_<core::ModuleClass::eCategory>("ModuleCategory")
		.value("None",core::ModuleClass::eNone)
		.value("Structure",core::ModuleClass::eStructure)
		.value("Rotation",core::ModuleClass::eRotation)
		.value("Position",core::ModuleClass::ePosition)
		.value("Scale",core::ModuleClass::eScale)
		.value("Primitive",core::ModuleClass::ePrimitive)
		.value("Width",core::ModuleClass::eWidth)
		.value("Color",core::ModuleClass::eColor)
	    .value("Tropism",core::ModuleClass::eTropism)
		.value("Request",core::ModuleClass::eRequest)
		.value("StringManipulation",core::ModuleClass::eStringManipulation)
		.value("PatternMatching",core::ModuleClass::ePatternMatching)
		.value("UserDefined",core::ModuleClass::eUserDefined)
		;

	class_<core::ModuleClassTable,boost::noncopyable>
	("ModuleClassTable", no_init)
	// .def("__repr__",&mc_repr)
	.def("get",&core::ModuleClassTable::get,return_value_policy<reference_existing_object>())
	.staticmethod("get")
	.def_readwrite("mandatory_declaration",&core::ModuleClassTable::mandatory_declaration)
	.def("size",&core::ModuleClassTable::size)
	.def("empty",&core::ModuleClassTable::empty)
	.def("getClasses",&py_modclasses)
	.def("getNames",&py_modnames)
	.def("find",(core::ModuleClassPtr(core::ModuleClassTable::*)(const std::string&) const)&core::ModuleClassTable::find)
	.def("find",(core::ModuleClassPtr(core::ModuleClassTable::*)(size_t) const )&core::ModuleClassTable::getClass)
	.def("remove",(bool(core::ModuleClassTable::*)(const core::ModuleClass *))&core::ModuleClassTable::remove)
	.def("remove",(bool(core::ModuleClassTable::*)(const std::string&))&core::ModuleClassTable::remove)
	.def("declare",(core::ModuleClassPtr(core::ModuleClassTable::*)(const std::string&))&core::ModuleClassTable::declare)
	.def("declare",(bool (core::ModuleClassTable::*)(core::ModuleClass *))&core::ModuleClassTable::declare)

	;
    core::ModuleClassList modulelist = core::ModuleClassTable::get().getClasses();
    for (core::ModuleClassList::const_iterator itmod = modulelist.begin(); itmod != modulelist.end(); ++itmod){
        if (LpyParsing::isValidVariableName((*itmod)->name))
            scope().attr((*itmod)->name.c_str()) = object(*itmod);
        for (std::vector<std::string>::const_iterator italias = (*itmod)->aliases.begin(); italias != (*itmod)->aliases.end(); ++italias){
            if (LpyParsing::isValidVariableName(*italias))
                scope().attr(italias->c_str()) = object(*itmod);
        }
    }
}

} // namespace lpy::python::wrapper
