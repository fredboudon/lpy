// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "module.h"
#include "../core/axialtree.h"

namespace lpy::cpp {

class AxialTree : public core::AxialTree<ParamModule> {
    using Base = core::AxialTree<ParamModule>;
public:
    using Base::Base;
};

using ModuleString = AxialTree;

} // namespace lpy::cpp
