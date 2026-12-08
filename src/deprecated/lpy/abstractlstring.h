// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "error.h"
#if __has_include("../../cpp/core/axialtree.h")
#include "../../cpp/core/axialtree.h"
#else
#include "../../lpy/core/axialtree.h"
#endif

namespace lpy::python::legacy {
template<class Module>
using AbstractLString = lpy::core::AxialTree<Module, PythonExc_IndexError>;
}
