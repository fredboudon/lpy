// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#if __has_include("../../cpp/core/debug_tool.h")
#include "../../cpp/core/debug_tool.h"
#else
#include "../../lpy/core/debug_tool.h"
#endif

#include "legacy_namespace.h"

namespace lpy::python::legacy {
using lpy::core::ProfilingTimer;
using lpy::core::start_timing;
using lpy::core::stop_timing;
using lpy::core::print_timing;
using lpy::core::reset_timing;
using lpy::core::set_debug_value;
using lpy::core::inc_debug_value;
using lpy::core::dec_debug_value;
using lpy::core::print_debug_values;
using lpy::core::reset_debug_values;
}
