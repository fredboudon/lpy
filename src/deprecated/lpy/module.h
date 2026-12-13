// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#if __has_include("../../cpp/python/module.h")
#include "../../cpp/python/module.h"
#else
#include "../../lpy/python/module.h"
#endif

#include "legacy_namespace.h"

namespace lpy::python::legacy {
using lpy::core::is_lower_scale;
using lpy::core::is_eq_scale;
using lpy::core::is_neq_scale;
using lpy::core::is_upper_scale;
using lpy::core::up_scale;
using lpy::core::down_scale;
}
