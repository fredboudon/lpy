// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "module.h"
#if __has_include("../../cpp/core/axialtree_manip.h")
#include "../../cpp/core/axialtree_manip.h"
#else
#include "../../lpy/core/axialtree_manip.h"
#endif

#include "legacy_namespace.h"

namespace lpy::python::legacy {
using lpy::core::endBracket;
using lpy::core::beginBracket;
using lpy::core::wellBracketed;
using lpy::core::parent;
using lpy::core::children;
using lpy::core::lateral_children;
using lpy::core::direct_child_from_previous_pos;
using lpy::core::direct_child;
using lpy::core::roots;
using lpy::core::complex;
using lpy::core::components;
using lpy::core::components_at_scale;
using lpy::core::predecessor_at_scale;
using lpy::core::successor_at_scale;
using lpy::core::predecessor_at_level;
using lpy::core::successor_at_level;
using lpy::core::next_module;
using lpy::core::previous_module;
using lpy::core::next_module_at_scale;
using lpy::core::next_module_at_level;
}
