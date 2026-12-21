// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../model/graphic_kind.h"
#include <plantgl/scenegraph/core/sceneobject.h>
#include <map>
#include <string>
#include <variant>

namespace lpy::core {

// Native API snapshots. A Function is represented by its source Curve2D.
// On input a default-constructed snapshot resets any graphical parameter.
struct RuntimeGraphic {
    GraphicKind kind = GraphicKind::None;
    PGL::SceneObjectPtr object;

    bool operator==(const RuntimeGraphic& other) const {
        return kind == other.kind && object == other.object;
    }
    bool operator!=(const RuntimeGraphic& other) const { return !(*this == other); }
};

using RuntimeParameterValue = std::variant<bool, std::int64_t, std::uint64_t, double, std::string, RuntimeGraphic>;
using RuntimeParameterValues = std::map<std::string, RuntimeParameterValue>;

struct RuntimeParameterInfo {
    std::string name;
    RuntimeParameterValue defaultValue;
    RuntimeParameterValue value;
};

} // namespace lpy::core
