// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "syntax_tree.h"
#include <functional>

namespace lpy::core::syntax {

enum class UnpackKind { Positional, Keywords };

struct UnpackNode {
    SourceSpan source;
    SourceSpan operand;
    UnpackKind kind;
};

struct LstringArguments {
    std::vector<SourceSpan> values;
    bool hasEmptyArgument = false;
    std::vector<UnpackNode> unpacking;
};

struct ModuleCaptureOperands {
    SourceSpan variable;
    SourceSpan target;
};

struct ModuleInsertionNode {
    SourceSpan expression;
};

struct LstringModule {
    SourceSpan source;
    SourceSpan name;
    std::optional<SourceSpan> argumentList;
    LstringArguments arguments;
    // Unparenthesized CPFG surface operand.
    std::optional<SourceSpan> shorthand;
    std::optional<ModuleCaptureOperands> capture;
    std::optional<ModuleInsertionNode> insertion;
};

struct LstringNode {
    SourceSpan source;
    std::vector<LstringModule> modules;
};

enum class ModuleForm { Plain, Surface, Insertion, Capture };

struct ModuleName {
    std::size_t length = 0;
    ModuleForm form = ModuleForm::Plain;
};

// Returns the first byte after a host token, or the input position for punctuation.
using ArgumentToken = std::function<std::size_t(std::string_view, std::size_t)>;

struct LstringOptions {
    char delimiter = '\0';
    // A backend can either mask host tokens in layout or recognize them inside arguments.
    bool hashComments = false; // Compatibility with existing aggregate initializers.
    ArgumentToken argumentToken;
    bool unpackArguments = false;
    char comment = 0;
};

// Names are resolved in source order at the point where a backend lowers the
// operand. Declarations and aliases can change the longest recognized prefix.
using ModuleResolver = std::function<ModuleName(SourceSpan)>;
using LstringComment = std::function<void(SourceSpan)>;

LPY_API LstringArguments parseLstringArguments(std::string_view source, std::string_view layout, SourceSpan span,
                                              const ArgumentToken& token = {});
LPY_API LstringNode parseLstring(std::string_view source, std::string_view layout, SourceSpan span,
                                const LstringOptions& options, const ModuleResolver& resolve,
                                const LstringComment& comment = {});

} // namespace core::syntax
