// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#if __has_include("../../cpp/core/consider.h")
#include "../../cpp/core/consider.h"
#include "../../cpp/core/lsysoptions.h"
#include "../../cpp/core/stringmatching.h"
#else
#include "../../lpy/core/consider.h"
#include "../../lpy/core/lsysoptions.h"
#include "../../lpy/core/stringmatching.h"
#endif

namespace lpy::core::render {}

namespace lpy::python::legacy {
using namespace lpy::python;
using lpy::core::ConsiderFilter;
using lpy::core::ConsiderFilterPtr;
using lpy::core::ModuleFilter;
using lpy::core::ModuleClass;
using lpy::core::ModuleClassList;
using lpy::core::ModuleClassPtr;
using lpy::core::ModuleClassTable;
using lpy::core::ParameterNameDict;
using lpy::core::StringMatching;
using lpy::core::DirectSlot;
using lpy::core::LsysOption;
using lpy::core::LsysOptionClassSlotValue;
using lpy::core::LsysOptionDirectSlotValue;
using lpy::core::LsysOptions;
using lpy::core::LsysOptionSlotValue;
using lpy::core::LsysOptionValue;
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
