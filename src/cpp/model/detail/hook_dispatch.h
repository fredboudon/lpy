// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../hooks.h"

namespace lpy::model::detail {
struct NoHook {};
template<class Invoke>
void invokeCallback(DerivationEvent& event, Invoke invoke) {
    if constexpr (std::is_same_v<std::decay_t<decltype(invoke())>, HookScene>) event.replaceScene(invoke());
    else invoke();
}
template<class WithScene, class WithEvent, class WithoutEvent>
int invokeHook(DerivationEvent* event, WithScene withScene, WithEvent withEvent, WithoutEvent withoutEvent) {
    if constexpr (!std::is_same_v<decltype(withScene(*event, event->scene())), NoHook>) {
        if (event) invokeCallback(*event, [&] { return withScene(*event, event->scene()); });
        return 1;
    } else if constexpr (!std::is_same_v<decltype(withEvent(*event)), NoHook>) {
        if (event) invokeCallback(*event, [&] { return withEvent(*event); });
        return 1;
    } else if constexpr (!std::is_same_v<decltype(withoutEvent()), NoHook>) {
        if (event) invokeCallback(*event, withoutEvent);
        return 1;
    }
    return 0;
}
} // namespace lpy::model::detail
