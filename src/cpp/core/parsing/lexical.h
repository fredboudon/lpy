// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../lpy_config.h"
#include <string_view>

LPY_BEGIN_NAMESPACE
namespace core::syntax {

constexpr bool isLetter(char ch) { return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z'); }
constexpr bool isDigit(char ch) { return ch >= '0' && ch <= '9'; }
constexpr bool isAlphanumeric(char ch) { return isLetter(ch) || isDigit(ch); }
constexpr bool isIdentifierStart(char ch) { return isLetter(ch) || ch == '_'; }
constexpr bool isIdentifierPart(char ch) { return isIdentifierStart(ch) || isDigit(ch); }

constexpr bool isIdentifier(std::string_view text)
{
    if (text.empty() || !isIdentifierStart(text.front())) return false;
    for (const auto ch : text)
        if (!isIdentifierPart(ch)) return false;
    return true;
}

constexpr bool isVariableName(std::string_view text, bool allowVariadic = false)
{
    const auto skipSpace = [&] {
        while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    };
    skipSpace();
    if (allowVariadic && !text.empty() && text.front() == '*') {
        text.remove_prefix(text.substr(0, 2) == "**" ? 2 : 1);
        skipSpace();
    }
    return isIdentifier(text);
}

constexpr bool isDecimalLiteral(std::string_view text)
{
    std::size_t pos = 0;
    const auto has = [&](char ch) { return pos < text.size() && text[pos] == ch; };
    const auto digits = [&] {
        const auto start = pos;
        while (pos < text.size() && isDigit(text[pos])) ++pos;
        return pos != start;
    };
    if (has('+') || has('-')) ++pos;
    bool hasDigits = digits();
    if (has('.')) {
        ++pos;
        hasDigits = digits() || hasDigits;
    }
    if (!hasDigits) return false;
    if (has('e') || has('E')) {
        ++pos;
        if (has('+') || has('-')) ++pos;
        if (!digits()) return false;
    }
    return pos == text.size();
}

} // namespace core::syntax
LPY_END_NAMESPACE
