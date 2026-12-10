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

#include "python/axialtree.h"
#include "python/matching.h"
#include "python/patternstring.h"
#include "python/nodemodule.h"
#include "core/axialtree_manip.h"
#include "python/axialtree_iter.h"
#include "export_lstring.h"
#include "cpp/patternmodule.h"
#include "tree_arguments.h"
#include <plantgl/python/export_list.h>
#include <boost/python/with_custodian_and_ward.hpp>

namespace lpy::python::wrapper {
using core::AxialTree;

using namespace boost::python;
#define bp boost::python


AxialTree::const_iterator int_to_iter(const AxialTree * tree, int pos)
{ 
  if(pos < 0)pos += tree->size();
  AxialTree::const_iterator beg = tree->begin();
  if(pos > 0 && pos <= tree->size())beg += pos;
  else if (pos == INT_MAX) return tree->end();
  else if(pos != 0){	
	PyErr_SetString(PyExc_IndexError, "index out of range");
    throw_error_already_set();
  }
  return beg;
}

using Cursor = AxialTree::const_iterator;

bool match(const AxialTree& tree, const PatternModule& pattern, Cursor pos) {
    ArgList captures;
    return pos != tree.end() && MatchingEngine::module_match(*pos, pattern, captures);
}

bool match(const AxialTree& tree, const PatternString& pattern, Cursor pos, Cursor& next) {
    Cursor last = pos;
    ArgList captures;
    return MatchingEngine::match(pos, tree.begin(), tree.end(), pattern.begin(), pattern.end(), next, last, {}, captures);
}

bool match(const AxialTree& tree, const PatternString& pattern, Cursor pos) {
    Cursor next = pos;
    return match(tree, pattern, pos, next);
}

bool reverse_match(const AxialTree& tree, const PatternString& pattern, Cursor pos) {
    Cursor next = pos;
    ArgList captures;
    return pos != tree.end() && MatchingEngine::reverse_match(pos, tree.begin(), tree.end(), pattern.rbegin(),
                                                               pattern.rend(), next, {}, captures);
}

bool leftmatch(const AxialTree& tree, const PatternString& pattern, Cursor pos) {
    Cursor next = pos;
    ArgList captures;
    return pattern.empty() || MatchingEngine::left_match(pos, tree.begin(), tree.end(), pattern.rbegin(),
                                                         pattern.rend(), next, {}, captures);
}

bool rightmatch(const AxialTree& tree, const PatternString& pattern, Cursor pos) {
    Cursor next = pos, last = pos;
    ArgList captures;
    return pattern.empty() || MatchingEngine::right_match(pos, tree.begin(), tree.end(), pattern.begin(),
                                                           pattern.end(), last, next, {}, captures);
}

#define PY_MATCH_WRAPPER(matchfunc) \
  bool py_##matchfunc(AxialTree * tree, const PatternModule& a, int pos) \
  {  return withTreeArguments<ParamModule>(*tree, [&](const auto& t) { return matchfunc(t,a,int_to_iter(&t,pos)); }); } \
  \
  bool py_##matchfunc(AxialTree * tree, const PatternString& a, int pos)  \
  {  return withTreeArguments<ParamModule>(*tree, [&](const auto& t) { return matchfunc(t,a,int_to_iter(&t,pos)); }); } \
  \
  bool py_##matchfunc(AxialTree * tree, const std::string& a, int pos)  \
  {  return py_##matchfunc(tree,PatternString(a),pos); } \

/*  \
  bool py_##matchfunc(AxialTree * tree, const list& a, int pos)  \
  {  return py_##matchfunc(tree,PatternString(a),pos); } \
  bool py_##matchfunc(AxialTree * tree, const tuple& a, int pos)  \
  \
  {  return matchfunc(*tree,PatternModule(a),int_to_iter(tree,pos)); }  */

#define PY_MATCH_WRAPPER_DEC(matchfunc) \
	def( #matchfunc,  (bool (*)(AxialTree*,const PatternString&,int))&py_##matchfunc ) \
    .def( #matchfunc,  (bool (*)(AxialTree*,const PatternModule&,int))&py_##matchfunc )  \
    .def( #matchfunc,  (bool (*)(AxialTree*,const std::string&,int))&py_##matchfunc )  \

/*    .def( #matchfunc,  (bool (*)(AxialTree*,const list&,int))&py_##matchfunc )  \
    .def( #matchfunc,  (bool (*)(AxialTree*,const tuple&,int))&py_##matchfunc )  */

PY_MATCH_WRAPPER(match)
PY_MATCH_WRAPPER(reverse_match)
PY_MATCH_WRAPPER(leftmatch)
PY_MATCH_WRAPPER(rightmatch)

AxialTree replacementTree(const object& value) {
    extract<tuple> args(value);
    if (args.check()) return AxialTree(ParamModule(args()));
    extract<const core::ParamModule&> module(value);
    if (module.check()) return AxialTree(module());
    extract<const AxialTree&> tree(value);
    if (tree.check()) return tree();
    extract<std::string> text(value);
    if (text.check()) return parseAxialTree(text());
    return axialTreeFromList(extract<list>(value)());
}

AxialTree replace(const AxialTree& tree, const object& predecessor, const object& successor) {
    const auto replacement = replacementTree(successor);
    extract<PatternModule> module(predecessor);
    if (module.check()) {
        const auto pattern = module();
        return tree.replaceMatches(replacement, [&](Cursor pos, Cursor& next) {
            next = std::next(pos);
            return match(tree, pattern, pos);
        });
    }
    extract<std::string> text(predecessor);
    const auto pattern = text.check() ? PatternString(text()) : extract<PatternString>(predecessor)();
    return tree.replaceMatches(replacement, [&](Cursor pos, Cursor& next) { return match(tree, pattern, pos, next); });
}

struct axialtree_from_str {
  static void* convertible(PyObject* py_obj){
    if( !PyUnicode_Check( py_obj ) ) return 0;
    return py_obj; 
  } 
  static void construct( PyObject* obj, boost::python::converter::rvalue_from_python_stage1_data* data){ 
   typedef boost::python::converter::rvalue_from_python_storage<AxialTree> vector_storage_t;  
   vector_storage_t* the_storage = reinterpret_cast<vector_storage_t*>( data ); 
   void* memory_chunk = the_storage->storage.bytes; 
   // boost::python::str py_str( boost::python::handle<>( boost::python::borrowed( obj ) ) ); 
   new (memory_chunk) AxialTree(parseAxialTree(extract<std::string>(obj)()));
   data->convertible = memory_chunk; 
  } 
  axialtree_from_str() { 
	boost::python::converter::registry::push_back( &convertible, &construct, boost::python::type_id<AxialTree>()); 
  } 
}; 

PyAxialTreeIterator py_at_iter(AxialTree * tree) { return PyAxialTreeIterator(*tree); }

AxialTree py_add_ax_tuple(AxialTree * first, const boost::python::tuple& pattern) 
{  AxialTree res(*first); res.append(ParamModule(pattern));  return res; }

AxialTree& py_iadd_ax_tuple(AxialTree * first, const boost::python::tuple& pattern) 
{   first->append(ParamModule(pattern));  return *first; }

void py_insert_ax_tuple(AxialTree * first, int i, const boost::python::tuple& pattern) 
{   first->setItemAt(i,ParamModule(pattern));  }

NodeModule py_node(AxialTree * lstring, int i) 
{   return NodeModule::generate(int_to_iter(lstring,i),lstring->const_begin(),lstring->const_end()); }


namespace {

std::string formatModules(Cursor first, Cursor last, bool repr = false) {
    std::string result;
    for (; first != last; ++first) result += formatModule(*first, repr);
    return result;
}

struct AxialTreePickle : pickle_suite {
    static tuple getstate(const AxialTree& tree)
    {
        list modules;
        for (const auto& module : tree)
            modules.append(bp::make_tuple(module.name(), object(module).attr("args")));
        return bp::make_tuple(modules);
    }

    static void setstate(AxialTree& tree, tuple state)
    {
        const list modules = extract<list>(state[0]);
        AxialTree restored;
        const auto count = len(modules);
        restored.reserve(count);
        for (Py_ssize_t i = 0; i < count; ++i) {
            const tuple entry = extract<tuple>(modules[i]);
            const std::string name = extract<std::string>(entry[0]);
            ParamModule module(core::ModuleClassTable::get().getClass(name), tuple());
            module.setPyArgs(extract<list>(entry[1]));
            restored.append(module);
        }
        tree = restored;
    }
};

} // namespace

void export_AxialTree() {

  class_<AxialTree>
	("AxialTree", init<>("AxialTree()"))
    .def("__init__", make_constructor(+[](const object& modules) { return new AxialTree(axialTreeFromList(list(modules))); }))
	.def(init<const AxialTree &>("AxialTree(AxialTree)"))
	.def(init<const core::ParamModule &>("AxialTree(Module)"))
	.def("__init__", make_constructor(+[](const std::string& source) { return new AxialTree(parseAxialTree(source)); }))
	.def("__init__", make_constructor(+[](const list& modules) { return new AxialTree(axialTreeFromList(modules)); }))
	.def("__init__", make_constructor(+[](const tuple& args) { if (!len(args) || extract<const core::ParamModule&>(args[0]).check())
            return new AxialTree(axialTreeFromList(list(args)));
        return new AxialTree(ParamModule(args)); }))
    .def_pickle(AxialTreePickle())
    .def(lstring_func<AxialTree>())
    .def("__str__", +[](const AxialTree& t) { return formatModules(t.begin(), t.end()); })
    .def("__repr__", +[](const AxialTree& t) { return "AxialTree(" + formatModules(t.begin(), t.end(), true) + ")"; })
    .def("str_slice", +[](const AxialTree& t, int i, int j) { const auto range = t.iterators(i, j);
        return formatModules(range.first, range.second); })
    .def("toAxialTree", +[](const AxialTree& t) {
        return withTreeArguments<ParamModule>(t, [](const auto& tree) { return tree; });
    }, "Copy the tree with Python argument storage.")
	.def("__iadd__", &py_iadd_ax_tuple, return_internal_reference<1>())
	.def("__add__", &py_add_ax_tuple)
	.def("insertAt",&py_insert_ax_tuple)

/*	.def("__iadd__", (AxialTree& (AxialTree::*)(const list&))&AxialTree::operator+=, return_internal_reference<1>())
	.def("__add__", (AxialTree (AxialTree::*)(const list&))&AxialTree::operator+)
	.def("insertAt",(void (AxialTree::*)(int,const list&))&AxialTree::insertAt)
 */
    .def(TreeSearchBindings<AxialTree, core::ParamModule, PatternModule>())
    .def("find", +[](const AxialTree& tree, const cpp::PatternModule& pattern, int first, int stop) {
        const auto end = stop == INT_MAX ? tree.end() : int_to_iter(&tree, stop);
        return iter_to_int(&tree, tree.find(pattern.name(), pattern.size(), int_to_iter(&tree, first), end));
    }, (arg("pattern"), arg("start") = 0, arg("end") = INT_MAX))
    .def( "replace",&replace ) 
	.PY_MATCH_WRAPPER_DEC(match)
	.PY_MATCH_WRAPPER_DEC(reverse_match)
	.PY_MATCH_WRAPPER_DEC(leftmatch)
	.PY_MATCH_WRAPPER_DEC(rightmatch)
    .def("__iter__", &py_at_iter)
    .def( "node", &py_node )
	;

    axialtree_from_str();

  class_<PyAxialTreeIterator >
	("AxialTreeIterator", init<AxialTree&>("AxialTreeIterator(AxialTree)"))
    .def("next",&PyAxialTreeIterator::next, (bp::arg("onlyConsidered")=false))
    .def("__next__",&PyAxialTreeIterator::next, (bp::arg("onlyConsidered")=false))
	.def("current",&PyAxialTreeIterator::currentValue)
	.def("__length_hint__",&PyAxialTreeIterator::size)
    .def("__iter__", +[](object self) { return self; })
	.def( "toEndBracket", &PyAxialTreeIterator::toEndBracket, (bp::arg("startingBeforePos")=false) )
	;

}

} // namespace lpy::python::wrapper
