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

LPY_BEGIN_NAMESPACE
namespace python {

ModuleClassPtr parseModuleClass(std::string::const_iterator begin, std::string::const_iterator end,
                                std::size_t& length)
{
    auto& table = ModuleClassTable::get();
    if (auto type = table.findPrefix(begin, end, length)) return type;
    if (table.mandatory_declaration || begin == end) return {};

    auto type = table.declare(std::string(1, *begin));
    LsysContext::currentContext()->declare(type);
    length = 1;
    return type;
}

} // namespace python
LPY_END_NAMESPACE
