// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "plot.h"
#include <plantgl/tool/sequencer.h>
#include <limits>
#include <stdexcept>

namespace lpy::core::render {
namespace detail {

template<class Context, class Derive, class Display, class Finish>
AxialTree runFrames(Context& context, const AxialTree& source, std::size_t start, std::size_t count,
                    bool stopAfterInitialFrame, Derive derive, Display display, Finish finish) {
    if (count > std::numeric_limits<std::size_t>::max() - start)
        throw std::overflow_error("LPy frame number exceeds the supported range");

    ContextMaintainer<Context> scope(&context);
    context.enableEarlyReturn(false);
    context.setAnimationEnabled(true);
    struct ResetAnimation {
        Context& context;
        ~ResetAnimation() {
            context.setAnimationEnabled(false);
            context.enableEarlyReturn(false);
        }
    } reset{context};

    auto tree = source;
    display(tree, false);
    finish(start, true);
    if (stopAfterInitialFrame && context.isEarlyReturnEnabled()) return tree;

    for (std::size_t offset = 0; offset < count; ++offset) {
        tree = derive(tree, start + offset);
        if (context.isFrameDisplayed()) display(tree, true);
        // Saving is independent of refresh. A hidden step saves the previous view.
        finish(start + offset + 1, false);
        if (context.isEarlyReturnEnabled()) break;
    }
    return tree;
}

} // namespace detail

template<class Context, class Derive, class Plot>
AxialTree animateFrames(Context& context, const AxialTree& source, double dt, std::size_t start,
                        std::size_t count, Derive derive, Plot plot) {
    TOOLS(Sequencer) timer(dt);
    return detail::runFrames(context, source, start, count, true, derive,
        [&](AxialTree& tree, bool reuseScene) {
            if (!reuseScene) context.set_animation_timestep(dt);
            timer.touch();
            plot(tree, reuseScene);
        },
        [&](std::size_t, bool initial) {
            if (!initial) timer.setTimeStep(context.get_animation_timestep());
        });
}

template<class Context, class Derive, class Plot>
void recordFrames(Context& context, const std::string& prefix, const AxialTree& source,
                  std::size_t start, std::size_t count, const std::string& suffix, Derive derive, Plot plot) {
    const auto width = std::to_string(start + count).size();
    // Historically recording processes its first step even if the initial plot requests a stop.
    detail::runFrames(context, source, start, count, false, derive, plot,
        [&](std::size_t index, bool) {
            const auto digits = std::to_string(index);
            saveImage(prefix + std::string(width - digits.size(), '0') + digits + '.' + suffix, suffix);
        });
}

// Shared public frame operations. The backend supplies its context, derivation and drawing.
template<class Backend>
class FrameExecution {
public:
    AxialTree animate() { return animate(backend().frameContext().get_animation_timestep()); }
    AxialTree animate(double dt) { return animate(dt, backend().derivationLength()); }
    AxialTree animate(double dt, std::size_t count) { return animate(dt, 0, count); }
    AxialTree animate(double dt, std::size_t start, std::size_t count) {
        return animate(backend().getAxiom(), dt, start, count);
    }
    AxialTree animate(const AxialTree& source, double dt, std::size_t start, std::size_t count) {
        return withFrames([&](auto& context, auto derive, auto draw) {
            return animateFrames(context, source, dt, start, count, derive, draw);
        });
    }

    void record(const std::string& prefix, const std::string& suffix = "png") {
        record(prefix, backend().derivationLength(), suffix);
    }
    void record(const std::string& prefix, std::size_t count, const std::string& suffix = "png") {
        record(prefix, 0, count, suffix);
    }
    void record(const std::string& prefix, std::size_t start, std::size_t count, const std::string& suffix = "png") {
        record(prefix, backend().getAxiom(), start, count, suffix);
    }
    void record(const std::string& prefix, const AxialTree& source, std::size_t start,
                std::size_t count, const std::string& suffix = "png") {
        withFrames([&](auto& context, auto derive, auto draw) {
            recordFrames(context, prefix, source, start, count, suffix, derive, draw);
        });
    }

protected:
    struct FrameLock {};
    FrameLock acquireFrameLock() const { return {}; }

private:
    Backend& backend() { return static_cast<Backend&>(*this); }

    template<class Operation>
    decltype(auto) withFrames(Operation operation) {
        auto& system = backend();
        [[maybe_unused]] auto lock = system.acquireFrameLock();
        return operation(system.frameContext(),
            [&](const AxialTree& tree, std::size_t step) {
                // Skipping interpretation for a hidden or cached frame retains
                // the query values already present in the tree.
                constexpr bool previouslyInterpreted = true;
                return system.deriveFrame(tree, step, previouslyInterpreted);
            },
            [&](AxialTree& tree, bool reuseScene) {
                system.plotWorkingTree(tree, reuseScene);
            });
    }
};

} // namespace lpy::core::render
