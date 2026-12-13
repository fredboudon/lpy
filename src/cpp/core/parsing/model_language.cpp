// SPDX-License-Identifier: GPL-2.0-or-later
#include "model_language.h"
#include "lexical.h"
#include "lpy_parser.h"
#include <algorithm>
#include <iterator>
#include <stdexcept>

namespace lpy::core::syntax {
namespace {

constexpr std::string_view keyword = "%language";
constexpr std::string_view utf8Bom = "\xef\xbb\xbf";

bool headerComment(std::string_view line)
{
    if (line.substr(0, 2) == "//") return true;
    if (line.front() != '#') return false;
    const auto word = trim(line.substr(1));
    const auto end = word.find_first_not_of("abcdefghijklmnopqrstuvwxyz_");
    const auto directive = word.substr(0, end);
    constexpr std::string_view preprocessor[] = {
        "include", "include_next", "import", "define", "undef", "if", "ifdef", "ifndef",
        "elif", "elifdef", "elifndef", "else", "endif", "line", "error", "warning", "pragma", "embed"
    };
    return std::find(std::begin(preprocessor), std::end(preprocessor), directive) == std::end(preprocessor);
}

[[noreturn]] void languageError(std::string_view filename, std::size_t line, const std::string& message)
{
    throw std::invalid_argument(std::string(filename.empty() ? "<string>" : filename) +
                                ": line " + std::to_string(line) + ": " + message);
}

} // namespace

bool isModelLanguageDirective(std::string_view line)
{
    line = trim(line);
    return line.substr(0, keyword.size()) == keyword &&
           (line.size() == keyword.size() || !isIdentifierPart(line[keyword.size()]));
}

std::optional<ModelLanguage> takeModelLanguage(std::string& source, std::string_view filename, std::string_view expected)
{
    const std::string_view text(source);
    const auto bomSize = text.substr(0, utf8Bom.size()) == utf8Bom ? utf8Bom.size() : 0;
    std::optional<ModelLanguage> language;
    std::size_t declarationStart = 0;
    std::size_t declarationEnd = 0;
    for (std::size_t start = bomSize, line = 1; start < text.size(); ++line) {
        const auto end = lineEnd(text, start);
        const auto raw = text.substr(start, end - start);
        const auto visible = trim(raw);
        if (isModelLanguageDirective(visible)) {
            if (language) languageError(filename, line, "duplicate %language declaration");
            const auto operand = trim(visible.substr(keyword.size()));
            if (operand.empty() || operand.front() != ':' || !isIdentifier(trim(operand.substr(1))))
                languageError(filename, line, "expected %language: <backend>");
            language = ModelLanguage{std::string(trim(operand.substr(1))), line};
            declarationStart = start;
            declarationEnd = end - (!raw.empty() && raw.back() == '\r');
        } else if (!visible.empty() && !headerComment(visible)) {
            break;
        }
        start = end < text.size() ? end + 1 : end;
    }

    if (language) {
        if (!expected.empty() && language->name != expected)
            languageError(filename, language->line, "model declares language '" + language->name +
                          "', but this backend is '" + std::string(expected) + "'");
        std::fill(source.begin() + declarationStart, source.begin() + declarationEnd, ' ');
        if (bomSize) source.erase(0, bomSize);
    }
    return language;
}

} // namespace lpy::core::syntax
