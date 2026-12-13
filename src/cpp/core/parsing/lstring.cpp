// SPDX-License-Identifier: GPL-2.0-or-later
#include "lstring.h"
#include "lexical.h"

namespace lpy::core::syntax {
namespace {

constexpr std::string_view whitespace = " \t\r\n";

void parseUnpacking(LstringArguments& arguments, std::string_view layout)
{
    bool keywords = false;
    for (const auto& span : arguments.values) {
        const auto text = span.text(layout);
        if (text.empty() || text.front() != '*') {
            if (keywords) throw ParseError("Positional argument follows keyword unpacking", span.line);
            continue;
        }
        const auto kind = text.substr(0, 2) == "**" ? UnpackKind::Keywords : UnpackKind::Positional;
        if (keywords && kind == UnpackKind::Positional)
            throw ParseError("Positional unpacking follows keyword unpacking", span.line);
        const auto start = kind == UnpackKind::Keywords ? 2 : 1;
        const auto operand = text.find_first_not_of(whitespace, start);
        if (operand == std::string_view::npos) throw ParseError("Missing unpacking operand", span.line);
        const auto line = span.line + std::count(text.begin(), text.begin() + operand, '\n');
        arguments.unpacking.push_back({span, {span.begin + operand, span.end, line}, kind});
        keywords |= kind == UnpackKind::Keywords;
    }
}

enum class ModuleSyntax { Bare, WithArguments, Variable, Capture, Surface };
constexpr ModuleSyntax moduleStringSyntax[2][3][3] = {
#include "../../module_string_syntax.inc"
};

struct Cursor {
    std::string_view layout;
    std::size_t offset;
    std::size_t line;

    void advance(std::size_t end) {
        line += std::count(layout.begin() + offset, layout.begin() + end, '\n');
        offset = end;
    }
};

LstringModule parseModule(Cursor& cursor, std::string_view source, const LstringOptions& options,
                          const ModuleResolver& resolve)
{
    const auto spelling = cursor.layout;
    const auto start = cursor.offset;
    const auto line = cursor.line;
    const auto ch = spelling[start];
    if (ch == '(' || ch == ')')
        throw ParseError(std::string("Found module named  '") + ch + "'", line);

    const auto end = lineEnd(spelling, start);
    const auto name = resolve({start, end, line});
    if (name.length == 0 || name.length > end - start)
        throw ParseError(std::string("Invalid symbol '") + ch + "' in AxialTree.", line);
    const auto nameEnd = start + name.length;
    cursor.advance(nameEnd);
    LstringModule module{{start, nameEnd, line}, {start, nameEnd, line}, {}, {}, {}, {}, {}};
    auto open = skipHorizontalSpace(spelling, nameEnd, spelling.size());
    if (open == spelling.size() || spelling[open] == options.delimiter) {
        if (name.form == ModuleForm::Insertion || name.form == ModuleForm::Capture)
            throw ParseError("Missing operand for '$'", line);
        return module;
    }
    const bool pattern = name.form == ModuleForm::Capture;
    const auto token = name.form == ModuleForm::Plain ? 0 : name.form == ModuleForm::Surface ? 2 : 1;
    const auto action = moduleStringSyntax[pattern][token][spelling[open] == '(' ? 1 : 2];
    if (action == ModuleSyntax::Bare) return module;
    if (action != ModuleSyntax::WithArguments) {
        cursor.advance(open);
        switch (action) {
        case ModuleSyntax::Bare:
        case ModuleSyntax::WithArguments: break;
        case ModuleSyntax::Surface:
            module.shorthand = SourceSpan{open, open + 1, cursor.line};
            cursor.advance(++open);
            break;
        case ModuleSyntax::Variable: {
            auto end = open;
            if (!isIdentifierStart(spelling[open])) throw ParseError("Expected a module variable after '$'", line);
            while (end < spelling.size() && isIdentifierPart(spelling[end])) ++end;
            module.insertion = ModuleInsertionNode{{open, end, cursor.line}};
            cursor.advance(end);
            break;
        }
        case ModuleSyntax::Capture: {
            const auto target = parseModule(cursor, source, options, [&](SourceSpan span) {
                const auto resolved = resolve(span);
                if (resolved.form != ModuleForm::Plain)
                    throw ParseError("Expected a module class after '$'", span.line);
                return resolved;
            });
            if (target.arguments.hasEmptyArgument || target.arguments.values.size() != 1)
                throw ParseError("Expected '$Module(variable)' in pattern", line);
            module.capture = ModuleCaptureOperands{target.arguments.values.front(), target.name};
            break;
        }
        }
    }
    if (open < spelling.size() && spelling[open] == '(') {
        const auto close = readModuleArguments(cursor.layout, open, [&](std::size_t pos) {
            return options.argumentToken ? options.argumentToken(cursor.layout, pos) : pos;
        }).close;
        if (close == spelling.size()) throw ParseError("Missing ')' in module arguments", line);
        module.argumentList = SourceSpan{open + 1, close, cursor.line};
        module.arguments = parseLstringArguments(source, cursor.layout, *module.argumentList, options.argumentToken);
        const auto& args = module.arguments.values;
        if (name.form == ModuleForm::Insertion) {
            if (module.arguments.hasEmptyArgument || args.size() != 1)
                throw ParseError("Expected one module expression in '$()'", line);
            module.insertion = ModuleInsertionNode{args.front()};
        } else if (name.form == ModuleForm::Capture) {
            if (module.arguments.hasEmptyArgument || args.size() != 2)
                throw ParseError("Expected '$(variable, Module)' in pattern", line);
            module.capture = ModuleCaptureOperands{args[0], args[1]};
        } else if (options.unpackArguments) parseUnpacking(module.arguments, cursor.layout);
        cursor.advance(close + 1);
    }
    module.source.end = cursor.offset;
    return module;
}

} // namespace

LstringArguments parseLstringArguments(std::string_view source, std::string_view layout, SourceSpan span,
                                      const ArgumentToken& token)
{
    LstringArguments result;
    std::vector<char> delimiters;
    auto start = span.begin;
    auto line = span.line;
    const auto append = [&](std::size_t end, bool separated) {
        const auto raw = source.substr(start, end - start);
        const auto first = raw.find_first_not_of(whitespace);
        if (first == std::string_view::npos) {
            result.hasEmptyArgument |= separated || !result.values.empty();
        } else {
            const auto argLine = line + std::count(raw.begin(), raw.begin() + first, '\n');
            result.values.push_back({start + first, start + raw.find_last_not_of(whitespace) + 1, argLine});
        }
        line += std::count(raw.begin(), raw.end(), '\n');
        start = end + 1;
    };
    for (auto pos = start; pos < span.end;) {
        if (token) {
            const auto next = token(layout, pos);
            if (next > pos) {
                pos = next;
                continue;
            }
        }
        const auto ch = layout[pos];
        if (ch == ',' && delimiters.empty()) append(pos, true);
        else if (ch == '(') delimiters.push_back(')');
        else if (ch == '[') delimiters.push_back(']');
        else if (ch == '{') delimiters.push_back('}');
        else if (!delimiters.empty() && delimiters.back() == ch) delimiters.pop_back();
        ++pos;
    }
    append(span.end, false);
    return result;
}

LstringNode parseLstring(std::string_view source, std::string_view layout, SourceSpan span,
                        const LstringOptions& options, const ModuleResolver& resolve, const LstringComment& comment)
{
    const auto spelling = layout.substr(0, span.end);
    Cursor cursor{spelling, span.begin, span.line};
    LstringNode node{span, {}};
    const auto marker = options.hashComments ? '#' : options.comment;
    while (cursor.offset < span.end && spelling[cursor.offset] != options.delimiter) {
        const auto ch = spelling[cursor.offset];
        if (whitespace.find(ch) != std::string_view::npos) cursor.advance(cursor.offset + 1);
        else if (marker && ch == marker) {
            const auto delimiter = spelling.find(options.delimiter, cursor.offset + 1);
            const auto end = std::min(delimiter, lineEnd(spelling, cursor.offset));
            if (comment) comment({cursor.offset, end, cursor.line});
            cursor.advance(end);
        } else {
            node.modules.push_back(parseModule(cursor, source, options, resolve));
        }
    }
    node.source.end = cursor.offset;
    return node;
}

} // namespace core::syntax
