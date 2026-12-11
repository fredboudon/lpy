// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "matching_backend.h"

namespace lpy::cpp {

using MatchingEngine = core::MatchingEngine<detail::MatchingBackend>;

} // namespace lpy::cpp
