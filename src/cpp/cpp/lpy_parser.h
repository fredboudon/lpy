// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include "../core/parsing/syntax_tree.h"

LPY_BEGIN_NAMESPACE
namespace cpp {

class LPY_API LpyParsing {
public:
    static core::syntax::SourceDocument parseDocument(std::string source, bool allowVariadicParameters = false);
    static core::syntax::SourceDocument readDocument(const std::string& filename, bool allowVariadicParameters = false);
};

} // namespace cpp

LPY_END_NAMESPACE
