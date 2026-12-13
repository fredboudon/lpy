// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "error.h"
#if __has_include("../../cpp/core/stringmatching.h")
#include "../../cpp/core/stringmatching.h"
#else
#include "../../lpy/core/stringmatching.h"
#endif

#include "legacy_namespace.h"

namespace lpy::python::legacy {
using lpy::core::StringMatching;
}
