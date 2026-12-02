// SPDX-License-Identifier: GPL-2.0-or-later
#include "cpp/module.h"

#include <cassert>

int main()
{
    using LPY(core::ModuleKind);
    using LPY(cpp::Module);
    using LPY(cpp::ParamModule);

    const Module open("[", ModuleKind::LeftBracket);
    const Module close("]", ModuleKind::ExactRightBracket);
    assert(open.isBracket() && open.isLeftBracket());
    assert(close.isBracket() && close.isExactRightBracket() && !close.isRightBracket());
    assert(Module("?Position").isRequest());
    assert(Module("None", ModuleKind::None).isNull());

    ParamModule original("A");
    original.append(2.0);
    auto copy = original;
    assert(copy == original && &copy.getParameterList() == &original.getParameterList());
    copy.prepend(1.0);
    copy.getAt(1) = 3.0;
    assert(copy.sameName(original) && copy != original);
    assert(original.size() == 1 && original.getParameterList().front() == 2.0);
    assert(copy.size() == 2 && copy.getParameterList().front() == 1.0);
    copy.delAt(0);
    copy.setAt(0, 2.0);
    assert(copy == original);
}
