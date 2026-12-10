// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "axialsequence.h"

namespace lpy::core {

class AxialTree : public AxialSequence<ParamModule> {
public:
    using AxialSequence::AxialSequence;
};

} // namespace lpy::core
