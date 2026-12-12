// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../lpy_config.h"
#include <algorithm>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace lpy::core::syntax {

enum class Directive {
    None, Axiom, DerivationLength, MaximumDepth, Production, Decomposition, Interpretation, Homomorphism,
    Group, EndGroup, EndLsystem, Consider, Ignore, Module, Undeclare, LpyImport
};

struct DirectiveToken {
    Directive kind = Directive::None;
    std::size_t length = 0;
};

LPY_API std::string_view matchKeyword(std::string_view source, std::size_t position, std::string_view word);
LPY_API DirectiveToken readDirective(std::string_view source, std::size_t position = 0);
LPY_API std::string_view trim(std::string_view source);
LPY_API bool isIndented(std::string_view line);
LPY_API std::size_t lineEnd(std::string_view source, std::size_t position);

struct ModuleDeclaration {
    std::string name;
    std::vector<std::string> parameters;
    std::optional<std::string> alias;
    bool hasParameterText = false;
    // Empty for untyped declarations, otherwise parallel to parameters.
    std::vector<std::string> parameterTypes;
};

using ModuleParameterParser = void (*)(std::string_view source, std::string_view layout,
                                       bool allowVariadicParameters, ModuleDeclaration&);

struct ModuleDeclarations {
    std::vector<ModuleDeclaration> modules;
    std::size_t end;
};

// Begins just after 'module' and stops before metadata, a comment or the line delimiter.
LPY_API ModuleDeclarations parseModuleDeclarations(std::string_view source, char delimiter = '\n',
                                                  bool allowVariadicParameters = false);
LPY_API ModuleDeclarations parseModuleDeclarations(std::string_view source, std::string_view layout,
                                                  char delimiter, bool allowVariadicParameters,
                                                  ModuleParameterParser parseParameters);
ModuleDeclarations parseModuleDeclarations(std::string_view source, std::string_view layout,
                                           char delimiter, bool allowVariadicParameters,
                                           ModuleParameterParser parseParameters, char comment);

struct ModuleNames {
    std::vector<std::string> modules;
    std::size_t end;
};

LPY_API ModuleNames parseModuleNames(std::string_view source, char delimiter = '\n');

struct ModuleMetadata {
    std::optional<std::string> scale;
    std::vector<std::string> bases;
    std::vector<std::string> otherAttributes;
};

struct ParsedModuleMetadata {
    ModuleMetadata metadata;
    std::size_t end;
};

// Begins at ':' when metadata is present. A backend can supply masked host tokens.
LPY_API ParsedModuleMetadata parseModuleMetadata(std::string_view source, std::string_view layout,
                                                 char delimiter = '\n');
// Return the first byte after a string or the unchanged offset for other tokens.
using ModuleStringScanner = std::size_t (*)(std::string_view, std::size_t);
ParsedModuleMetadata parseModuleMetadata(std::string_view source, std::string_view layout,
                                         char delimiter, char comment, ModuleStringScanner scanString);

struct RuleExtent {
    std::size_t length;
    std::size_t newlines;
    std::vector<std::size_t> unindentedBlankLines;
};

// 'layout' has the same offsets as the source. A backend can mask host-language tokens
// that span lines (e.g. C++ raw strings) before scanning indentation.
LPY_API RuleExtent readRule(std::string_view layout);

enum class RuleBody { Code, Successor };

struct RuleHeader {
    std::size_t end;
    std::size_t body;
    RuleBody kind = RuleBody::Code;
    bool isStatic = false;
};

LPY_API RuleHeader splitRule(std::string_view source);

struct ModuleArguments {
    std::size_t close;
    std::size_t lastComma;
    std::size_t lastTopLevelComma;
};

struct NoToken {
    constexpr std::size_t operator()(std::size_t position) const { return position; }
};

// The backend may supply a lexical scanner or an input with strings and
// comments already masked. Argument expressions stay in the host language.
template<class SkipToken = NoToken>
ModuleArguments readModuleArguments(std::string_view source, std::size_t open, SkipToken skipToken = {})
{
    auto depth = 1u;
    auto lastComma = open + 1;
    auto separator = std::string_view::npos;
    for (auto pos = open + 1; pos < source.size();) {
        const auto next = skipToken(pos);
        if (next != pos) {
            pos = next;
            continue;
        }
        switch (source[pos]) {
        case '(': ++depth; break;
        case ')': if (--depth == 0) return {pos, lastComma, separator}; break;
        case ',':
            lastComma = pos;
            if (depth == 1) separator = pos;
            break;
        }
        ++pos;
    }
    return {source.size(), lastComma, separator};
}

enum class ProductionCommand { Produce, Nproduce, MakeString };
LPY_API std::size_t skipHorizontalSpace(std::string_view source, std::size_t position, std::size_t limit);
LPY_API std::optional<ProductionCommand> productionCommandAt(std::string_view source, std::size_t position);
LPY_API std::string_view productionKeyword(ProductionCommand command);

enum class ContextSide { Left, Right };

LPY_API std::string_view contextQueryKeyword(ContextSide side);

} // namespace core::syntax
