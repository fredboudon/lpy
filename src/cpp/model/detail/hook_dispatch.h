// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../hooks.h"

namespace lpy::model::detail {
struct NoHook {};
template<bool ReturnCommands, class Invoke>
void invokeCallback(DerivationEvent& event, Invoke invoke) {
    using Result = std::decay_t<decltype(invoke())>;
    if constexpr (ReturnCommands && std::is_same_v<Result, LpyString>) {
        Producer emit{event.context, event.access.emitCommands};
        for (const auto& module : invoke()) emit(module);
    } else if constexpr (std::is_same_v<Result, HookScene>) {
        event.replaceScene(invoke());
    } else {
        invoke();
    }
}

template<bool ReturnCommands = false, class WithScene, class WithEvent, class WithoutEvent>
int invokeHook(DerivationEvent* event, WithScene withScene, WithEvent withEvent, WithoutEvent withoutEvent) {
    if constexpr (!std::is_same_v<decltype(withScene(*event, event->scene())), NoHook>) {
        if (event) invokeCallback<ReturnCommands>(*event, [&] { return withScene(*event, event->scene()); });
        return 1;
    } else if constexpr (!std::is_same_v<decltype(withEvent(*event)), NoHook>) {
        if (event) invokeCallback<ReturnCommands>(*event, [&] { return withEvent(*event); });
        return 1;
    } else if constexpr (!std::is_same_v<decltype(withoutEvent()), NoHook>) {
        if (event) invokeCallback<ReturnCommands>(*event, withoutEvent);
        return 1;
    }
    return 0;
}
} // namespace lpy::model::detail
