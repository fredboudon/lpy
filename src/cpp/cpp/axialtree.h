// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "module.h"
#include "../core/axialtree.h"

LPY_BEGIN_NAMESPACE
namespace cpp {

class AxialTree : public core::AxialTree<ParamModule> {
    using Base = core::AxialTree<ParamModule>;
public:
    using Base::Base;
};

using ModuleString = AxialTree;

} // namespace cpp
LPY_END_NAMESPACE
