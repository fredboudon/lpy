// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "nativearguments.h"
#include "../core/runtimeparameters.h"
#include <plantgl/scenegraph/function/function.h>

namespace lpy::cpp::detail {

// All PlantGL objects and refcounts live in the host. A generated slot,
// a captured value and a tree can share an immutable snapshot independently
// of the lifetime of the loaded library.
struct RuntimeGraphicData {
    GraphicAccess access;
    PGL::SceneObjectPtr object;
    PGL::QuantisedFunctionPtr function;

    static const RuntimeGraphicData& get(const ObjectView& view) {
        return *static_cast<const RuntimeGraphicData*>(view.value);
    }

    static ObjectValue create(GraphicKind expected, const core::RuntimeGraphic& source);
};

} // namespace lpy::cpp::detail
