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

#include "axialtree_io.h"
#include "../core/render/text.h"
#include "patternstring.h"
#include "lpy_parser.h"
#include "../core/tracker.h"
#include "matching.h"
#include <plantgl/python/pyseq_iterator.h>

using namespace boost::python;

namespace lpy::python {

/*---------------------------------------------------------------------------*/

core::AxialTree parseAxialTree(const std::string& source) {
    core::AxialTree tree;
    for (const auto& [id, arguments] : LpyParsing::parselstring(source))
        tree.push_back(ParamModule(id, arguments));
    return tree;
}

core::AxialTree axialTreeFromList(const boost::python::list& modules) {
    core::AxialTree tree;
    PySeqIterator items(modules);
    while (items.is_valid()) {
        const object item = items.next();
        extract<size_t> id(item);
        extract<std::string> text(item);
        extract<tuple> args(item);
        extract<const core::AxialTree&> nested(item);
        if (id.check()) tree.push_back(ParamModule(id()));
        else if (text.check()) tree.append(parseAxialTree(text()));
        else if (args.check()) tree.push_back(ParamModule(args()));
        else if (nested.check()) tree.append(nested());
        else tree.push_back(extract<const core::ParamModule&>(item)());
    }
    return tree;
}

namespace {
std::string pythonText(const object& value, bool repr) {
    return extract<std::string>(repr ? getFunctionRepr()(value) : boost::python::str(value))();
}

template<class T>
std::string scalarText(T value, bool repr) { return pythonText(object(value), repr); }

const core::render::TextFormat pythonFormat{
    scalarText<bool>, scalarText<std::int64_t>, scalarText<std::uint64_t>, scalarText<double>,
    [](std::string_view value, bool repr) { return pythonText(object(std::string(value)), repr); }
};
}

std::string formatField(const core::ParamModule& module, std::size_t index, const core::render::TextFormat&, bool repr) {
    return pythonText(module.readArguments<ParamModule::ParameterList>().at(index), repr);
}

std::string moduleString(const core::ParamModule& module, bool repr) {
    return core::render::formatModule(module, pythonFormat, repr);
}

std::string axialTreeString(core::AxialTree::const_iterator first, core::AxialTree::const_iterator last, bool repr) {
    return core::render::formatTree(first, last, pythonFormat, repr);
}

} // namespace lpy::python
