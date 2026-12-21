// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "hooks.h"

namespace lpy::model {

using Scalar = detail::LpyScalar;
using Module = detail::LpyModule;
using String = detail::LpyString;
using Iterator = detail::LpyIterator;
using Capture = detail::LpyCapture;
using Captures = detail::LpyCaptures;
using Appearance = detail::Graphic<GraphicKind::Appearance>;
using Curve2D = detail::Graphic<GraphicKind::Curve2D>;
using Function = detail::Graphic<GraphicKind::Function>;
using Geometry = detail::Graphic<GraphicKind::Geometry>;

} // namespace lpy::model

#include "detail/runtime_parameters.h"

// Declare a runtime parameter at namespace scope in a compiled LPy model.
// The model reads the typed value directly and updates come from the LPy host.
#define LPY_PARAMETER(Type, Name, ...) \
    namespace { \
    ::lpy::model::detail::RuntimeParameterSlot<Type> lpy_parameter_slot_##Name{ \
        #Name, []() { return ::lpy::model::detail::runtimeParameterDefault<Type>((__VA_ARGS__)); }}; \
    } \
    [[maybe_unused]] static const Type& Name = lpy_parameter_slot_##Name.get()
