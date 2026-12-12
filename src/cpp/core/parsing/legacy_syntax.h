// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lexical.h"
#include "syntax_tree.h"

// Frozen defaults for the original core entry points. They must work even
// when neither backend is linked. New backends supply their own HostPolicy.
namespace lpy::core::syntax::legacy {

inline std::size_t quotedAttributeEnd(std::string_view text, std::size_t pos)
{
    const char ch = text[pos];
    if (ch != '"' && ch != '\'') return pos;
    const bool triple = pos + 2 < text.size() && text[pos + 1] == ch && text[pos + 2] == ch;
    const auto end = quotedTokenEnd(text, pos, text.substr(pos, triple ? 3 : 1), '\\', true);
    if (end == text.npos) throw std::runtime_error("Unterminated module attribute string");
    return end;
}

// Compatibility for callers of Parser::parse/rule/code using the original enum.
inline HostPolicy policyFor(HostSyntax host)
{
    if (host == HostSyntax::Indented) {
        HostPolicy policy{"{([", "})]"};
        policy.comment = '#';
        policy.continuation = '\\';
        policy.declaration = "def";
        policy.skipEmbeddedOperands = true;
        policy.extendedDirectives = true;
        policy.rawModules = true;
        policy.moduleString = quotedAttributeEnd;
        return policy;
    }
    HostPolicy policy{"{", "}"};
    policy.terminator = ';';
    policy.moduleComment = '#';
    policy.moduleString = quotedAttributeEnd;
    policy.inlineRules = false;
    policy.qualified = [](std::string_view layout, std::size_t pos) {
        return followsOperator(layout, pos, {".", "::", "->"});
    };
    return policy;
}

} // namespace lpy::core::syntax::legacy
