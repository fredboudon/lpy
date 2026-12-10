// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/axialtree.h"

namespace lpy::cpp::wrapper {

class AxialTreeCpp : public core::AxialTree {
public:
    using core::AxialTree::AxialTree;
    explicit AxialTreeCpp(const core::AxialTree& tree) : core::AxialTree(tree) {}
};

} // namespace lpy::cpp::wrapper
