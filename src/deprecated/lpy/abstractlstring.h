// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "error.h"
#if __has_include("../../cpp/core/axialsequence.h")
#include "../../cpp/core/axialsequence.h"
#else
#include "../../lpy/core/axialsequence.h"
#endif

namespace lpy::python::legacy {
template<class Module>
using AbstractLString = lpy::core::AxialSequence<Module, PythonExc_IndexError>;
}
