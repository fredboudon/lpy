// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "plot.h"

namespace lpy::core::render {

template<class Backend>
class InterpretationExecution {
public:
    AxialTree interpret(AxialTree& source) const {
        const auto& system = backend();
        [[maybe_unused]] auto lock = system.acquireExecutionLock();
        decltype(auto) turtle = system.interpretationTurtle();
        return system.interpretWorkingTree(source, turtle, true);
    }

    AxialTree interpret(const AxialTree& source) const {
        auto working = source;
        return interpret(working);
    }

    PGL::ScenePtr sceneInterpretation(const AxialTree& source) const {
        [[maybe_unused]] auto lock = backend().acquireExecutionLock();
        auto working = source;
        return sceneForWorkingTree(working);
    }

protected:
    // The calling operation owns the lock and can retain query writes in its tree.
    PGL::ScenePtr sceneForWorkingTree(AxialTree& source) const {
        const auto& system = backend();
        decltype(auto) turtle = system.interpretationTurtle();
        return makeScene(turtle, [&](PGL::PglTurtle& target) {
            system.interpretWorkingTree(source, target, false);
        });
    }

private:
    const Backend& backend() const { return static_cast<const Backend&>(*this); }
};

} // namespace lpy::core::render
