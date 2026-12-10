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

#include "python/axialtree.h"
#include "python/packedargs.h"
#include "python/matching.h"
#include "export_module.h"
#undef bp
#include "cpp/conversions.h"

#include <plantgl/tool/util_string.h>
#include <plantgl/scenegraph/pgl_version.h>

namespace lpy::python::wrapper {

#if PGL_VERSION < 0x020700
#error You should upgrade your version of PlantGL
#endif

using namespace boost::python;
#define bp boost::python

std::string getname(Module * m){
  return m->name();
}


namespace {
template<class... Args>
core::ParamModule* makeParameterModule(Args... args) {
    return new core::ParamModule(ParamModule(args...));
}

namespace native = lpy::cpp;
namespace bindings = lpy::cpp::wrapper;
using Stored = core::ParamModule;

// The bound value owns its argument block. All Python operations choose the
// accessor from that block, including after a tree or system has been released.
class BoundModule : public ParamModule {
public:
    using ParamModule::ParamModule;
    bool nativeStorage() const { return hasArgumentLayout<native::NativeArguments>(); }
    object field(std::size_t i) const {
        return nativeStorage() ? bindings::python_field(*this, i) : getAt(i);
    }
    object getItemAt(int i) const { return field(getValidIndex(i)); }
    void setItemAt(int i, const object& value) { setField(getValidIndex(i), value); }
    void setField(std::size_t i, const object& value) {
        if (nativeStorage()) editArguments<native::NativeArguments>().set(i, bindings::pattern_value(value));
        else setAt(i, value);
    }
    void append(const object& value) {
        if (nativeStorage()) editArguments<native::NativeArguments>().push_back(bindings::pattern_value(value));
        else ParamModule::append(value);
    }
    void prepend(const object& value) {
        if (nativeStorage()) {
            auto& args = editArguments<native::NativeArguments>();
            args.insert(args.begin(), bindings::pattern_value(value));
        } else ParamModule::prepend(value);
    }
    list getPyArgs() const { return getSliceItemAtUnchecked(0, size()); }
    list getSliceItemAt(int first, int last) const {
        std::size_t begin, end;
        getValidIndices(first, last, begin, end);
        return getSliceItemAtUnchecked(begin, end);
    }
    void setPyArgs(const list& args) {
        if (!nativeStorage()) { ParamModule::setPyArgs(args); return; }
        auto count = static_cast<std::size_t>(len(args));
        if (count != size()) delSlice(0, size());
        for (std::size_t i = 0; i < count; ++i) {
            if (i < size()) setField(i, args[i]);
            else append(args[i]);
        }
    }
    tuple toTuple() const { tuple result(name()); result += tuple(getPyArgs()); return result; }
    object getParameter(const std::string& name) const { return field(getValidParameterPosition(name)); }
    void setParameter(const std::string& name, const object& value) { setField(getValidParameterPosition(name), value); }
    void getNamedParameters(dict& result, std::size_t from) const {
        const auto names = getParameterNames();
        for (auto i = from; i < names.size(); ++i) result[names[i]] = getParameter(names[i]);
    }
    std::string format(bool repr) const {
        if (!nativeStorage()) return repr ? ParamModule::repr() : ParamModule::str();
        if (empty()) return name();
        list parts;
        for (std::size_t i = 0; i < size(); ++i) {
            if (readArguments<native::NativeArguments>().field(i).scalar.kind == native::detail::ScalarKind::Object)
                parts.append("<C++ object>");
            else if (repr) parts.append(getFunctionRepr()(field(i)));
            else parts.append(bp::str(field(i)));
        }
        return name() + "(" + extract<std::string>(bp::str(",").join(parts))() + ")";
    }
private:
    list getSliceItemAtUnchecked(std::size_t first, std::size_t last) const {
        list result;
        for (auto i = first; i < last; ++i) result.append(field(i));
        return result;
    }
};

template<class ModuleType>
struct ModuleConverter {
    static PyObject* convert(const ModuleType& module) {
        Stored result(module);
        if constexpr (std::is_same_v<ModuleType, native::ParamModule>) {
            if (!result.hasArgumentLayout<native::NativeArguments>()) result.editArguments<native::NativeArguments>();
        }
        return incref(object(result).ptr());
    }
    static void* convertible(PyObject* obj) {
        return extract<const Stored&>(obj).check() ? obj : nullptr;
    }
    static void construct(PyObject* obj, converter::rvalue_from_python_stage1_data* data) {
        const auto& stored = extract<const Stored&>(obj)();
        auto* space = reinterpret_cast<converter::rvalue_from_python_storage<ModuleType>*>(data)->storage.bytes;
        const bool nativeSource = stored.hasArgumentLayout<native::NativeArguments>();
        constexpr bool nativeTarget = std::is_same_v<ModuleType, native::ParamModule>;
        if (nativeSource == nativeTarget) new (space) ModuleType(stored);
        else {
            auto converted = [&]() {
                if constexpr (nativeTarget) return ModuleType(stored.getClass());
                else return ModuleType(stored.getClass(), tuple());
            }();
            BoundModule source(stored);
            for (std::size_t i = 0; i < stored.size(); ++i) {
                if constexpr (nativeTarget) converted.append(bindings::pattern_value(source.field(i)));
                else converted.append(source.field(i));
            }
            if constexpr (nativeTarget) converted.template ensureArgumentLayout<native::NativeArguments>();
            new (space) ModuleType(converted);
        }
        data->convertible = space;
    }
    static void install() {
        to_python_converter<ModuleType, ModuleConverter>();
        converter::registry::push_back(convertible, construct, type_id<ModuleType>());
    }
};
}

std::string formatModule(const core::ParamModule& module, bool repr) {
    return BoundModule(module).format(repr);
}

void export_Module(){

	class_<PackedArgs> ("PackedArgs", init<boost::python::object>("PackedArgs"));

  class_<Module>
	("Module", init<const std::string&>("Module(name)"))
    .def(init<const Module &>("Module(Module)"))
    .def(init<const core::ModuleClassPtr>("Module(Module)"))
	.def("__str__", &Module::str)
	.def("__repr__",&Module::repr)
	.add_property("name",getname,&Module::setName)
    .def(self == self)
    .def(self != self)
	.def("isLeftBracket", &Module::isLeftBracket)
	.def("isRightBracket", &Module::isRightBracket)
	.def("isBracket", &Module::isBracket)
	.def("isRequest", &Module::isRequest)
	.def("isNull", &Module::isNull)
	.def("isCut", &Module::isCut)
	.add_property("mclass", &Module::getClass)
	.def("scale", &Module::scale)
	.def("isinstance", &Module::isinstance)
	.def("isIgnored", &Module::isIgnored<core::ConsiderFilterPtr>)
	.def("isConsidered", &Module::isConsidered<core::ConsiderFilterPtr>)
	;

  using Stored = core::ParamModule;
  using Obj = const object&;
  using Name = const std::string&;
  class_<Stored, std::shared_ptr<Stored>, bases<Module>>("ParamModule", no_init)
    .def("__init__", make_constructor(&makeParameterModule<Name>))
    .def("__init__", make_constructor(&makeParameterModule<const Stored&>))
    .def("__init__", make_constructor(&makeParameterModule<tuple>))
    .def("__init__", make_constructor(&makeParameterModule<core::ModuleClassPtr, tuple>))
    .def("__init__", make_constructor(&makeParameterModule<list>))
    .def("__init__", make_constructor(&makeParameterModule<Name, Obj>))
    .def("__init__", make_constructor(&makeParameterModule<Name, Obj, Obj>))
    .def("__init__", make_constructor(&makeParameterModule<Name, Obj, Obj, Obj>))
    .def("__init__", make_constructor(&makeParameterModule<Name, Obj, Obj, Obj, Obj>))
    .def("__init__", make_constructor(&makeParameterModule<Name, Obj, Obj, Obj, Obj, Obj>))
    .def("__str__", +[](const Stored& m) { return formatModule(m, false); })
    .def("__repr__", +[](const Stored& m) { return formatModule(m, true); })
    .def(module_func<BoundModule, Stored>())
    .def("getParameterNames", +[](const Stored& m) { return bindings::python_list(m.getParameterNames()); })
    .def("getNamedParameters", +[](const Stored& m, std::size_t from) {
        dict result;
        BoundModule(m).getNamedParameters(result, from);
        return result;
    }, (arg("fromIndex") = 0))
    .def("match", +[](const Stored& m, Name name, size_t count) { return m.name() == name && m.size() == count; })
    .def("__eq__", +[](const Stored& m, Name name) { return m.name() == name; });

  ModuleConverter<ParamModule>::install();
  ModuleConverter<native::ParamModule>::install();
}

} // namespace lpy::python::wrapper
