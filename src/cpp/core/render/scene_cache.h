// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <plantgl/scenegraph/scene/scene.h>
#include <optional>
#include <utility>

namespace lpy::core::render {

struct HookSceneResult {
    // An explicit null replacement invalidates the cache.
    std::optional<PGL::ScenePtr> replacement;
    // A snapshot is only a fallback. A disengaged value leaves the cache alone.
    std::optional<PGL::ScenePtr> snapshot;
};

class SceneCache {
public:
    PGL::ScenePtr get() const { return scene_; }
    void set(PGL::ScenePtr scene) { scene_ = std::move(scene); }
    void clear() { set({}); }

    template<class Compute>
    PGL::ScenePtr reuseOrCompute(bool reuse, Compute compute) const {
        return reuse && scene_ ? scene_ : compute();
    }

private:
    PGL::ScenePtr scene_;
};

} // namespace lpy::core::render
