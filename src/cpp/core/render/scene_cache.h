// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <plantgl/scenegraph/scene/scene.h>
#include <utility>

namespace lpy::core::render {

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
