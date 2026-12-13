// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../core/parsing/pattern.h"
#include <cstdio>
#include <cstdlib>

namespace lpy::python {

// Diagnostic stream for the grammar checker. Only grammar symbols and actions
// are emitted, so embedded Python and module names need no escaping.
inline const char* parserTracePath()
{
    return std::getenv("LPY_PARSER_TRACE");
}

inline void traceParser(const char* path, const char* grammar, int lineno,
                 const std::vector<std::string>& tokens, const std::vector<std::string>& actions)
{
    if (!path || !*path) return;
    std::string record = std::string(grammar) + '\t' + std::to_string(lineno) + '\t';
    for (const auto& token : tokens) record += token + ' ';
    record += '\t';
    for (const auto& action : actions) record += action + ' ';
    record += '\n';
    if (auto* file = std::fopen(path, "ab")) {
        std::fwrite(record.data(), 1, record.size(), file);
        std::fclose(file);
    }
}

inline void traceBodyModules(const char* keyword, int lineno, bool wrapped, bool closed, bool hasModules)
{
    const auto path = parserTracePath();
    if (!path || !*path) return;
    std::vector<std::string> tokens{keyword};
    if (wrapped) tokens.emplace_back("(");
    if (hasModules) tokens.emplace_back("MODULE_STRING");
    if (closed) tokens.emplace_back(")");
    traceParser(path, "construct", lineno, tokens,
                {std::string(keyword) == "-->" ? "arrow" : keyword});
}

// Trace the resolved syntax tree, without re-tokenizing the original input.
template<class Terms, class ModuleOf>
void traceModules(const Terms& terms, ModuleOf moduleOf, bool production, int line)
{
    const auto path = parserTracePath();
    if (!path || !*path) return;
    std::vector<std::string> tokens, actions;
    for (const auto& term : terms) {
        const auto& module = moduleOf(term);
        tokens.emplace_back(module.capture || module.insertion ? "GET_MODULE" :
                            module.shorthand ? "SURFACE" : "MODULE");
        if (module.shorthand) tokens.emplace_back("SURFACE_LABEL");
        if (module.argumentList) tokens.emplace_back("ARGUMENTS");
        else if (module.capture) tokens.emplace_back("CAPTURED_MODULE");
        else if (module.insertion) tokens.emplace_back("VARIABLE");
        actions.emplace_back(module.shorthand ? "surface" : module.argumentList ? "with_arguments" :
                             module.capture ? "capture" : module.insertion ? "variable" : "bare");
    }
    traceParser(path, production ? "production_string" : "pattern_string", line, tokens, actions);
}

} // namespace lpy::python
