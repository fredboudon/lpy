// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "plot.h"
#include <plantgl/tool/sequencer.h>
#include <limits>
#include <optional>
#include <stdexcept>

namespace lpy::core::render {
namespace detail {

template<class Context>
class AnimationScope {
public:
    explicit AnimationScope(Context& context) : context_(context) {
        context_.enableEarlyReturn(false);
        context_.setAnimationEnabled(true);
    }

    ~AnimationScope() {
        context_.setAnimationEnabled(false);
        context_.enableEarlyReturn(false);
    }

    AnimationScope(const AnimationScope&) = delete;
    AnimationScope& operator=(const AnimationScope&) = delete;

private:
    Context& context_;
};

template<class Context, class Derive, class Display, class Finish>
AxialTree runFrames(Context& context, const AxialTree& source, std::size_t start, std::size_t count,
                    bool stopAfterInitialFrame, Derive derive, Display display, Finish finish) {
    if (count > std::numeric_limits<std::size_t>::max() - start)
        throw std::overflow_error("LPy frame number exceeds the supported range");

    ContextMaintainer<Context> scope(&context);
    AnimationScope animation(context);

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
    struct PreparedFrame {
        AxialTree tree;
        PGL::ScenePtr scene;
        bool stopped;
    };

    // Let an event loop schedule frames and publish them after all native hooks finish.
    PreparedFrame prepareAnimationFrame(const AxialTree& source, std::optional<std::size_t> step) {
        auto& system = backend();
        [[maybe_unused]] auto lock = system.acquireExecutionLock();
        auto& context = system.backendContext();
        ContextMaintainer scope(&context);
        detail::AnimationScope animation(context);

        auto tree = step ? system.deriveFrame(source, *step, true) : source;
        PGL::ScenePtr scene;
        if (!step || context.isFrameDisplayed()) {
            scene = system.lastComputedScene_.reuseOrCompute(step.has_value(), [&] {
                return system.sceneForWorkingTree(tree);
            });
            system.postDraw(tree);
        }
        return {std::move(tree), std::move(scene), context.isEarlyReturnEnabled()};
    }

    AxialTree animate() { return animateFrom(nullptr, std::nullopt, 0, std::nullopt); }
    AxialTree animate(double dt) { return animateFrom(nullptr, dt, 0, std::nullopt); }
    AxialTree animate(double dt, std::size_t count) { return animate(dt, 0, count); }
    AxialTree animate(double dt, std::size_t start, std::size_t count) {
        return animateFrom(nullptr, dt, start, count);
    }
    AxialTree animate(const AxialTree& source, double dt, std::size_t start, std::size_t count) {
        return animateFrom(&source, dt, start, count);
    }

    void record(const std::string& prefix, const std::string& suffix = "png") {
        recordFrom(prefix, nullptr, 0, std::nullopt, suffix);
    }
    void record(const std::string& prefix, std::size_t count, const std::string& suffix = "png") {
        record(prefix, 0, count, suffix);
    }
    void record(const std::string& prefix, std::size_t start, std::size_t count, const std::string& suffix = "png") {
        recordFrom(prefix, nullptr, start, count, suffix);
    }
    void record(const std::string& prefix, const AxialTree& source, std::size_t start,
                std::size_t count, const std::string& suffix = "png") {
        recordFrom(prefix, &source, start, count, suffix);
    }

private:
    Backend& backend() { return static_cast<Backend&>(*this); }

    AxialTree animateFrom(const AxialTree* source, std::optional<double> dt, std::size_t start,
                          std::optional<std::size_t> count) {
        return withFrames([&](auto& context, auto derive, auto draw) {
            return animateFrames(context, source ? *source : backend().getAxiom(),
                dt.value_or(context.get_animation_timestep()), start, count.value_or(backend().derivationLength()),
                derive, draw);
        });
    }

    void recordFrom(const std::string& prefix, const AxialTree* source, std::size_t start,
                    std::optional<std::size_t> count, const std::string& suffix) {
        withFrames([&](auto& context, auto derive, auto draw) {
            recordFrames(context, prefix, source ? *source : backend().getAxiom(), start,
                count.value_or(backend().derivationLength()), suffix, derive, draw);
        });
    }

    template<class Operation>
    decltype(auto) withFrames(Operation operation) {
        auto& system = backend();
        [[maybe_unused]] auto lock = system.acquireExecutionLock();
        return operation(system.backendContext(),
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
