// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include "../core/parsing/syntax_tree.h"

namespace lpy::cpp {

class LPY_CPP_API LpyParsing {
public:
    static core::syntax::SourceDocument parseDocument(std::string source, bool allowVariadicParameters = false);
    static core::syntax::SourceDocument readDocument(const std::string& filename, bool allowVariadicParameters = false);
};

} // namespace lpy::cpp
