// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#if __has_include("../../cpp/core/lpy_config.h")
#include "../../cpp/core/lpy_config.h"
#else
#include "../../lpy/core/lpy_config.h"
#endif

namespace lpy::core::render {}

namespace lpy::python::legacy {
using namespace lpy::python;
namespace core = lpy::core;
namespace python = lpy::python;
namespace cpp = lpy::cpp;
namespace render = lpy::core::render;
}

namespace LPY = lpy::python::legacy;

#undef LPY_USING_NAMESPACE
#define LPY_USING_NAMESPACE using namespace LPY;
#undef LPY_USING
#define LPY_USING(obj) using LPY::obj;
#undef LPY
#define LPY(obj) LPY::obj
