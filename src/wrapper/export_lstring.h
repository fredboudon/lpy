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

#include "core/axialtree.h"
#include <plantgl/python/boost_python.h>
#include <plantgl/python/export_list.h>

namespace lpy::python::wrapper {



template<class LString>
LString py_lstring_mult(const LString& lstring, int i) {
	LString res(lstring);
	res.mult(i);
	return res;
}

template<class LString>
LString& py_lstring_imult(LString* lstring, int i) {
	lstring->mult(i);
	return *lstring;
}

template<class LString>
boost::python::object iter_to_int(const LString* tree, typename LString::const_iterator pos)
{ 
  if (pos == tree->end()) return boost::python::object();
  else return boost::python::object(tree->pos(pos));
}

template<class LString>
boost::python::object veciter_to_list(const LString* tree, std::vector<typename LString::const_iterator> res)
{
  typedef std::vector<typename LString::const_iterator> IterVector;
  typedef typename IterVector::const_iterator IterVectorIterator;
  if (res.empty()) return boost::python::object();
  else if (res.size() == 1) 
	return boost::python::object(tree->pos(res[0]));
  else {
	boost::python::list l;
	for(IterVectorIterator _it = res.begin(); _it != res.end(); _it++)
		  l.append(tree->pos(*_it));
	return l;
  }
}


template<class LString>
typename LString::const_iterator int_to_iter(const LString* tree, int pos)
{ 
  size_t len= tree->size();
  if(pos < 0)pos += len;
  typename LString::const_iterator beg = tree->begin();
  if(pos > 0 && pos <= len)beg += pos;
  else if(pos != 0){
    PyErr_SetString(PyExc_IndexError, "index out of range");
    boost::python::throw_error_already_set();
  }
  return beg;
}


// The element binding selects the parameter representation. The search uses only
// the class name and arity, so both public tree types can share these overloads.
template<class Tree, class Module, class Pattern>
struct TreeSearchBindings : boost::python::def_visitor<TreeSearchBindings<Tree, Module, Pattern>> {
    template<class Class>
    void visit(Class& cls) const {
        using namespace boost::python;
        cls.def("count", +[](const Tree& tree, const std::string& name) { return tree.count(name); })
           .def("count", +[](const Tree& tree, const std::string& name, std::size_t arity) { return tree.count(name, arity); })
           .def("count", +[](const Tree& tree, const Module& module) { return tree.count(module); })
           .def("find", +[](const Tree& tree, const std::string& name, int start, int stop) {
               return iter_to_int(&tree, tree.find(name, bound(tree, start), bound(tree, stop)));
           }, (arg("pattern"), arg("start") = 0, arg("end") = INT_MAX))
           .def("find", +[](const Tree& tree, const Pattern& pattern, int start, int stop) {
               return iter_to_int(&tree, tree.find(pattern.name(), pattern.size(), bound(tree, start), bound(tree, stop)));
           }, (arg("pattern"), arg("start") = 0, arg("end") = INT_MAX));
    }

private:
    static typename Tree::const_iterator bound(const Tree& tree, int index) {
        return index == INT_MAX ? tree.end() : int_to_iter(&tree, index);
    }
};

template<class LString>
boost::python::object py_roots(const LString* tree, const core::ModuleFilter* filter = nullptr)
{ return veciter_to_list(tree,tree->roots(filter)); }

template<class LString>
boost::python::object py_parent(const LString* tree, int pos, const core::ModuleFilter* filter = nullptr)
{ return iter_to_int(tree,tree->parent(int_to_iter(tree,pos), filter)); }

template<class LString>
boost::python::object py_children(const LString* tree, int pos, const core::ModuleFilter* filter = nullptr)
{ return veciter_to_list(tree,tree->children(int_to_iter(tree,pos),filter)); }

template<class LString>
boost::python::object py_lateral_children(const LString* tree, int pos, const core::ModuleFilter* filter = nullptr)
{ return veciter_to_list(tree,tree->lateral_children(int_to_iter(tree,pos),filter)); }

template<class LString>
boost::python::object py_direct_child(const LString* tree, int pos, const core::ModuleFilter* filter = nullptr)
{ return iter_to_int(tree,tree->direct_child(int_to_iter(tree,pos),filter)); }

template<class LString>
boost::python::object py_typed_children(const LString* tree, int pos, char edge_type, const core::ModuleFilter* filter = nullptr)
{ if (edge_type == '<') return py_direct_child<LString>(tree,pos,filter);
  else if (edge_type == '+') return py_lateral_children<LString>(tree,pos,filter);
  else {
    PyErr_SetString(PyExc_ValueError, "invalid edge type");
    boost::python::throw_error_already_set();
    return boost::python::object();
  }
}

template<class LString>
boost::python::object py_endBracket(const LString* tree, int pos, bool startingBeforePos)
{ return iter_to_int(tree,tree->endBracket(int_to_iter(tree,pos),startingBeforePos)); }

template<class LString>
boost::python::object py_beginBracket(const LString* tree, int pos, bool startingAfterPos)
{ return iter_to_int(tree,tree->beginBracket(int_to_iter(tree,pos),startingAfterPos)); }

template<class LString>
boost::python::object py_complex1(const LString* tree, int pos, int scale, const core::ModuleFilter* filter = nullptr)
{ return iter_to_int(tree,tree->complex(int_to_iter(tree,pos),scale,filter)); }

template<class LString>
boost::python::object py_complex(const LString* tree, int pos, const core::ModuleFilter* filter = nullptr)
{ return iter_to_int(tree,tree->complex(int_to_iter(tree,pos),filter)); }

template<class LString>
boost::python::object py_components(const LString* tree, int pos, const core::ModuleFilter* filter = nullptr)
{ return veciter_to_list(tree,tree->components(int_to_iter(tree,pos),filter) ); }

template<class LString>
boost::python::object py_components_at_scale(const LString* tree, int pos, int scale, const core::ModuleFilter* filter = nullptr)
{ return veciter_to_list(tree,tree->components_at_scale(int_to_iter(tree,pos),scale,filter)); }

template<class LString>
boost::python::object py_successor_at_scale(const LString* tree, int pos, int scale, const core::ModuleFilter* filter = nullptr)
{ return iter_to_int(tree,successor_at_scale(int_to_iter(tree,pos),scale,tree->const_end(),filter)); }

template<class LString>
boost::python::object py_successor_at_level(const LString* tree, int pos, int scale, const core::ModuleFilter* filter = nullptr)
{ return iter_to_int(tree,successor_at_level(int_to_iter(tree,pos),scale,tree->const_end(),filter)); }

template<class LString>
boost::python::object py_predecessor_at_scale(const LString* tree, int pos, int scale, const core::ModuleFilter* filter = nullptr)
{ return iter_to_int(tree,predecessor_at_scale(int_to_iter(tree,pos),scale,tree->const_begin(),tree->const_end(),filter)); }

template<class LString>
boost::python::object py_predecessor_at_level(const LString* tree, int pos, int scale, const core::ModuleFilter* filter = nullptr)
{ return iter_to_int(tree,predecessor_at_level(int_to_iter(tree,pos),scale,tree->const_begin(),tree->const_end(),filter)); }

template<class LString>
LString& py_iadd_lstring(LString * first, const LString& pattern) 
{ first->append(pattern);  return *first; }

template<class LString, class Module>
LString& py_iadd_lstring_mod(LString * first, const Module& pattern)
{ first->append(pattern);  return *first; }

template<class LString, class Module>
LString py_add_lstring_mod(LString * first, const Module& pattern)
{  LString res(*first); res.append(pattern);  return res; }

template<class LString>
LString py_add_lstring(LString * first, const LString& pattern) 
{  LString res(*first); res.append(pattern);  return res; }

template<class LString>
void py_append_lstring(LString * first, const std::string& pattern) { first->append(LString(pattern)); }

template<class LString>
void py_prepend_lstring(LString * first, const std::string& pattern) { first->prepend(LString(pattern)); }

template<class LString>
void py_insert_lstring(LString * first, int i, const std::string& pattern) { first->insertItemAt(i,LString(pattern)); }


struct LStringSlice {
    Py_ssize_t start, stop, step, size;

    LStringSlice(const boost::python::slice& slice, std::size_t length) {
        if (PySlice_GetIndicesEx(slice.ptr(), length, &start, &stop, &step, &size) < 0)
            boost::python::throw_error_already_set();
    }
};

template<class LString>
LString py_getslice(const LString& tree, const boost::python::slice& input)
{
    const LStringSlice slice(input, tree.size());
    if (slice.size == 0) return {};
    if (slice.step == 1) return LString(tree.cbegin() + slice.start, tree.cbegin() + slice.stop);

    LString result;
    for (Py_ssize_t count = 0; count < slice.size; ++count)
        result.append(tree[slice.start + count * slice.step]);
    return result;
}

template<class LString>
void py_delslice(LString& tree, const boost::python::slice& input)
{
    const LStringSlice slice(input, tree.size());
    if (slice.size == 0) return;
    if (slice.step == 1) {
        tree.removeRange(slice.start, slice.stop);
        return;
    }

    // Delete from right to left so earlier positions stay valid.
    for (Py_ssize_t count = 0; count < slice.size; ++count) {
        const auto offset = slice.step < 0 ? count : slice.size - count - 1;
        tree.erase(tree.cbegin() + slice.start + offset * slice.step);
    }
}

template<class LString, bool BorrowModule = true, class Module = typename LString::ModuleType>
class lstring_func : public boost::python::def_visitor<lstring_func<LString, BorrowModule, Module>>
{

    friend class boost::python::def_visitor_access;

    template<class Class>
    void visit(Class& c) const
    {
        if constexpr (std::is_same_v<LString, core::AxialTree>) {
            c.def("__getitem__", &LString::borrowModule);
        } else if constexpr (BorrowModule) {
            c.def("__getitem__", &LString::getItemAt, boost::python::return_internal_reference<1>());
        } else {
            c.def("__getitem__", +[](const LString& tree, int index) {
                try { return Module(tree.getItemAt(index)); }
                catch (const std::out_of_range&) {
                    PyErr_SetString(PyExc_IndexError, "index out of range");
                    boost::python::throw_error_already_set();
                    throw;
                }
            });
        }
        if constexpr (std::is_constructible_v<LString, std::string>) {
            c.def("append", &py_append_lstring<LString>)
             .def("prepend", &py_prepend_lstring<LString>)
             .def("insertAt", &py_insert_lstring<LString>);
        }
        c.def("argSize", &LString::size)
         .def("empty", &LString::empty)
         .def("clear", &LString::clear)
         .def("__len__", &LString::size)
         .def("__getitem__",&py_getslice<LString>)
		 .def("__setitem__",+[](LString& s, int i, const Module& m) { s.setItemAt(i, m); })
		 .def("__delitem__",&LString::removeItemAt)
		 .def("__delitem__",&py_delslice<LString>)
		 .def("append",+[](LString& s, const Module& m) { s.append(m); })
		 .def("append",+[](LString& s, const LString& other) { s.append(other); })
		 .def("__iadd__",&py_iadd_lstring<LString>, boost::python::return_internal_reference<1>())
		 .def("__iadd__",&py_iadd_lstring_mod<LString, Module>, boost::python::return_internal_reference<1>())
		 .def("__add__",&py_add_lstring<LString>)
		 .def("__add__",&py_add_lstring_mod<LString, Module>)
		 .def("prepend",+[](LString& s, const Module& m) { s.prepend(m); })
		 .def("prepend",+[](LString& s, const LString& other) { s.prepend(other); })
		 .def("insertAt",+[](LString& s, int i, const Module& m) { s.insertItemAt(i,m); })
		 .def("insertAt",+[](LString& s, int i, const LString& other) { s.insertItemAt(i, other); })
		 .def("__mul__",&py_lstring_mult<LString>)
		 .def("__imul__",&py_lstring_imult<LString>, boost::python::return_internal_reference<1>())

		 .def(boost::python::self == boost::python::self)
		 .def(boost::python::self != boost::python::self)

		 .def( "wellBracketed", &LString::wellBracketed )
		 .def( "isAPath", &LString::isAPath )
		 .def( "hasRequestModule", &LString::hasRequestModule )

		 .def( "roots",  &py_roots<LString>, (boost::python::arg("filter") = boost::python::object()) )
		 .def( "parent", &py_parent<LString>, (boost::python::arg("pos"),boost::python::arg("filter") = boost::python::object()) )
		 .def( "children",   &py_children<LString>, (boost::python::arg("pos"),boost::python::arg("filter") = boost::python::object()) )
		 .def( "children",   &py_typed_children<LString>, (boost::python::arg("pos"),boost::python::arg("edge_type"),boost::python::arg("filter") = boost::python::object()) )
		 
		 .def( "lateral_children", &py_lateral_children<LString>, (boost::python::arg("pos"),boost::python::arg("filter") = boost::python::object()) )
		 .def( "direct_child", &py_direct_child<LString>, (boost::python::arg("pos"),boost::python::arg("filter") = boost::python::object()) )
		 .def( "endBracket", &py_endBracket<LString>, (bp::arg("startingBeforePos")=false) ) 
		 .def( "beginBracket", &py_beginBracket<LString>, (bp::arg("startingAfterPos")=false) ) 
         .def( "complex", &py_complex1<LString>, (boost::python::arg("pos"),boost::python::arg("filter") = boost::python::object()) )
         .def( "complex", &py_complex<LString>, (boost::python::arg("pos"),boost::python::arg("scale"),boost::python::arg("filter") = boost::python::object()) )
         .def( "components", &py_components<LString>, (boost::python::arg("pos"),boost::python::arg("filter") = boost::python::object()) )
         .def( "components_at_scale", &py_components_at_scale<LString>, (boost::python::arg("pos"),boost::python::arg("scale"),boost::python::arg("filter") = boost::python::object()) )
		 .def( "successor_at_scale", &py_successor_at_scale<LString>, (boost::python::arg("pos"),boost::python::arg("scale"),boost::python::arg("filter") = boost::python::object()) )
		 .def( "successor_at_level", &py_successor_at_level<LString>, (boost::python::arg("pos"),boost::python::arg("level"),boost::python::arg("filter") = boost::python::object()) )
		 .def( "predecessor_at_scale", &py_predecessor_at_scale<LString>, (boost::python::arg("pos"),boost::python::arg("scale"),boost::python::arg("filter") = boost::python::object()) )
		 .def( "predecessor_at_level", &py_predecessor_at_level<LString>, (boost::python::arg("pos"),boost::python::arg("level"),boost::python::arg("filter") = boost::python::object()) )
		 ;
    }
};

} // namespace lpy::python::wrapper
