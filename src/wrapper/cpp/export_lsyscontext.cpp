// SPDX-License-Identifier: GPL-2.0-or-later
#include "../export_api.h"
#include "export_cpp.h"
#include "matching_conversions.h"
#include "cpp/lsyscontext.h"

namespace lpy::cpp::wrapper {

using namespace lpy::cpp::wrapper;

namespace {
using LPY(cpp::LsysContext);

} // namespace

void export_cpp_lsyscontext()
{
    auto context = bp::class_<LsysContext, boost::noncopyable>("LsysContextCpp");
    context.def(lpy::python::wrapper::ContextBindings<LsysContext, core::AxialTree>())
        .def("clear", &LsysContext::clear)
        .def("undeclare", &LsysContext::undeclare)
        .def("nproduce", +[](LsysContext& context, const bp::object& production) {
            context.nproduce(module_string(production));
        })
        .def("set_nproduction", +[](LsysContext& context, const bp::object& production) {
            context.set_nproduction(module_string(production));
        });
    context.attr("declare") = context.attr("declareModule");

    bp::def("nproduceCpp", +[](const bp::object& production) { LPY(cpp::nproduce)(module_string(production)); },
            "Append modules to the active C++ rule's production.");
}

} // namespace lpy::cpp::wrapper
