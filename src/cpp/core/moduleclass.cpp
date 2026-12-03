// SPDX-License-Identifier: GPL-2.0-or-later
#include "moduleclass.h"

LPY_BEGIN_NAMESPACE
namespace core {

#define LPY_DEFINE_PREDEFINED(Name) ModuleClassPtr ModuleClass::Name;
PREDEFINED_MODULE_APPLY(LPY_DEFINE_PREDEFINED)
#undef LPY_DEFINE_PREDEFINED

ModuleClassTable& ModuleClassTable::get()
{
    static ModuleClassTable table;
    return table;
}

ModuleClassList& ModuleClass::getPredefinedClasses()
{
    static ModuleClassList classes;
    return classes;
}

} // namespace core
LPY_END_NAMESPACE
