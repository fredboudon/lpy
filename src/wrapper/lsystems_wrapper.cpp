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

#include <iostream>
#include <boost/python.hpp>
#include "export_lsystem.h"
#include "export_api.h"
#include "cpp/lsystem.h"
#include "python/lsystem.h"
#include "core/model_loader.h"
#include "cpp/export_cpp.h"
#include "python/module.h"
#include "python/lsyscontext.h"
#include "python/lpyrun.h"
#include "core/tracker.h"
#include "core/lsystem.h"

#include <Python.h>

#include <plantgl/gui/base/application.h>

using namespace boost::python;
namespace lpy::python::wrapper {

namespace {

template<class System>
object wrapModel(std::unique_ptr<System> system)
{
    using Wrap = typename manage_new_object::apply<System*>::type;
    return object(handle<>(Wrap{}(system.release())));
}

const core::ModelLoaderRegistry<object>& modelLoaders()
{
    static const auto registry = [] {
        core::ModelLoaderRegistry<object> loaders;
        loaders.registerBackend<python::Lsystem>(wrapModel<python::Lsystem>);
        loaders.registerBackend<cpp::Lsystem>(wrapModel<cpp::Lsystem>);
        return loaders;
    }();
    return registry;
}

object load_model(const object& filename)
{
    return modelLoaders().load(filesystem_path(filename));
}

std::string resolve_model_language(std::string source, const object& filename, const std::string& fallback)
{
    return modelLoaders().resolveLanguage(std::move(source), filesystem_path(filename), fallback);
}

} // namespace

void cleanLpy() 
{
    // Check if python is still alive before deleting objects
    if (!Py_IsInitialized()) { 
        return;
    }
    // printf("Clean LPy ... \n");
#ifdef TRACKER_ENABLED
    std::cerr << "****** pre-cleaning *******" << std::endl;
    core::Tracker::printReport();
#endif
    python::clearModuleClasses();
    ViewerApplication::exit ();
    GlobalContext::cleanup();
    LsysContext::cleanContexts();
#ifdef TRACKER_ENABLED
    std::cerr << "****** post-cleaning ******" << std::endl;
    core::Tracker::printReport();
#endif
    // printf("Clean LPy ... done\n");
}


} // namespace lpy::python::wrapper

BOOST_PYTHON_MODULE(__lpy_kernel__)
{
    using namespace lpy::python;
    using namespace lpy::python::wrapper;
    using namespace lpy::cpp::wrapper;
    Lpy_Initialize();
    initializeModuleClasses();
    register_exception_translator<lpy::core::ConcurrentExecution>(+[](const lpy::core::ConcurrentExecution& error) {
        PyErr_SetString(PyExc_ValueError, error.what());
    });
    
	export_Options();
	export_ModuleClass();
	export_Module();
    export_Consider();
	export_PatternModule();
	export_AxialTree();
	export_PatternString();
    export_NodeModule();
    export_Interpretation();
    export_LsysRule();
    export_LsysContext();
    export_Lsystem();
    export_plot();
	export_parser();
    export_StringMatching();
    export_Debugger();
    export_cpp_modules();
    export_cpp_patterns();
    export_cpp_matching();
    export_cpp_lsyscontext();
    export_cpp_lsysrule();
    export_cpp_lsystem();
    def("load_model", &load_model, arg("filename"),
        "Load an L-system using its %language header or its legacy file extension.");
    def("resolve_model_language", &resolve_model_language,
        (arg("source"), arg("filename") = "", arg("fallback") = ""),
        "Resolve an L-system source buffer's language without loading the model.");
	def("cleanLpy",&cleanLpy);
};
