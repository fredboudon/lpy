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

} // namespace lpy::core::render
