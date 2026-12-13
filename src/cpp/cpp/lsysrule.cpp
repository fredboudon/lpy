// SPDX-License-Identifier: GPL-2.0-or-later
#include "lsysrule.h"

namespace lpy::core {

template<>
auto MatchingRule<cpp::detail::RuleBackend>::activeMatch() -> MatchScope*&
{
    static thread_local MatchScope* scope = nullptr;
    return scope;
}

} // namespace lpy::core
