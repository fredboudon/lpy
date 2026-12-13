// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../core/parsing/syntax_tree.h"
#include "../core/parsing/lstring.h"

namespace lpy::python {

struct ParsedModule {
    std::size_t id;
    std::string rawArguments;
    std::vector<std::string> arguments;
    bool hasUnpacking = false;
    bool isInsertion = false;
};

std::string pythonLayout(std::string_view source);
core::syntax::LstringNode readPythonLstring(std::string_view source, core::syntax::SourceSpan span,
                                            std::string::const_iterator origin, char delimiter, bool production,
                                            int lineno);
std::vector<ParsedModule> materializePythonLstring(const core::syntax::LstringNode& node, std::string_view source);
core::syntax::CodeBody parsePythonBody(const std::string& source, std::string_view layout,
                                       core::syntax::SourceSpan span, core::syntax::CodeScope scope,
                                       bool knownLines = true);

} // namespace lpy::python
