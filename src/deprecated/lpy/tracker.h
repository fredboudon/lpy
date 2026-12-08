// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#if __has_include("../../cpp/core/tracker.h")
#include "../../cpp/core/tracker.h"
#else
#include "../../lpy/core/tracker.h"
#endif

#include "legacy_namespace.h"

#ifdef TRACKER_ENABLED
namespace lpy::python::legacy { using lpy::core::Tracker; }
#endif
