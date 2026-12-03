// SPDX-License-Identifier: GPL-2.0-or-later
#include "pattern.h"
#include "lexical.h"

LPY_BEGIN_NAMESPACE
namespace core::syntax {

PatternArgumentNode parsePatternArgument(std::string_view layout, SourceSpan span, PatternArgumentOptions options)
{
    const auto text = span.text(layout);
    if (text == "-" || (options.underscoreIgnored && text == "_"))
        return CaptureNode{span, CaptureKind::Ignored, {}};

    auto pos = std::size_t{0};
    auto kind = CaptureKind::Named;
    if (!text.empty() && text.front() == '*') {
        pos = text.substr(0, 2) == "**" ? 2 : 1;
        kind = pos == 2 ? CaptureKind::KeywordPack : CaptureKind::PositionalPack;
    }
    if (pos == text.size() || !isIdentifierStart(text[pos])) return FixedValueNode{span};
    while (pos < text.size() && isIdentifierPart(text[pos])) ++pos;
    CaptureNode capture{{span.begin, span.begin + pos, span.line}, kind, {}};
    auto expr = text.find_first_not_of(" \t\r\n", pos);
    if (expr == std::string_view::npos) return capture;

    if (expr > pos && text.substr(expr, 2) == "if" &&
        (expr + 2 == text.size() || !isIdentifierPart(text[expr + 2]))) {
        expr = text.find_first_not_of(" \t\r\n", expr + 2);
        if (expr == std::string_view::npos) throw ParseError("Missing expression after 'if' in pattern", span.line, true);
    } else if (options.implicitConstraint) {
        // Historical LPy accepts conditions beginning directly with the capture name.
        expr = 0;
    } else {
        return FixedValueNode{span};
    }
    const auto line = span.line + std::count(text.begin(), text.begin() + expr, '\n');
    capture.constraint = ConstraintNode{{span.begin + expr, span.end, line}};
    return capture;
}

PatternParser::PatternParser(std::string_view source, std::string_view layout, LstringOptions options,
                             ModuleResolver resolve, ResolvePatternOperator classify,
                             PatternArgumentOptions arguments, LstringComment comment)
    : source_(source), layout_(layout), options_(std::move(options)), resolve_(std::move(resolve)),
      classify_(std::move(classify)), arguments_(arguments), comment_(std::move(comment))
{}

PatternNode PatternParser::parse(SourceSpan span) const
{
    return parse(span, options_);
}

PatternNode PatternParser::parse(SourceSpan span, const LstringOptions& options) const
{
    auto lstring = parseLstring(source_, layout_, span, options, resolve_, comment_);
    PatternNode pattern{lstring.source, {}};
    pattern.terms.reserve(lstring.modules.size());
    for (auto& module : lstring.modules) {
        const auto kind = classify_(module.name);
        auto nested = module.capture ? PatternExpression{moduleCapture(*module.capture)}
                                     : expression(kind, module.arguments, module.source.line);
        auto ordinary = std::holds_alternative<std::monostate>(nested) && kind != ModuleKind::ModuleCapture
                        ? arguments(module.arguments) : std::vector<PatternArgumentNode>{};
        pattern.terms.push_back({std::move(module), std::move(nested), std::move(ordinary)});
    }
    return pattern;
}

PatternExpression PatternParser::expression(ModuleKind kind, const LstringArguments& arguments, std::size_t line) const
{
    const auto& args = arguments.values;
    auto options = options_;
    options.delimiter = '\0';
    switch (kind) {
    case ModuleKind::Alternative: {
        if (args.size() < 2) throw ParseError("Not enough parameters in Or module", line, true);
        AlternativeNode alternative;
        alternative.choices.reserve(args.size());
        for (const auto& choice : args) alternative.choices.push_back(parse(choice, options));
        return alternative;
    }
    case ModuleKind::Repetition:
        if (args.empty()) throw ParseError("No Matching Pattern in RepExp module", line, true);
        if (args.size() > 3) throw ParseError("Too much parameters in RepExp module", line, true);
        return RepetitionNode{parse(args.front(), options),
                              args.size() > 1 ? std::optional{args[1]} : std::nullopt,
                              args.size() > 2 ? std::optional{args[2]} : std::nullopt};
    case ModuleKind::IteratorCapture: {
        if (arguments.hasEmptyArgument || args.size() != 1)
            throw ParseError("Expected '?I(variable)' in pattern", line, true);
        const auto argument = parsePatternArgument(layout_, args.front(), {false, arguments_.implicitConstraint});
        const auto* capture = std::get_if<CaptureNode>(&argument);
        if (!capture || capture->kind != CaptureKind::Named)
            throw ParseError("Expected a named iterator capture in '?I'", args.front().line, true);
        return IteratorCaptureNode{*capture};
    }
    default:
        return {};
    }
}

ModuleCaptureNode PatternParser::moduleCapture(ModuleCaptureOperands operands) const
{
    const auto variable = parsePatternArgument(layout_, operands.variable, {false, arguments_.implicitConstraint});
    const auto* capture = std::get_if<CaptureNode>(&variable);
    if (!capture || capture->kind != CaptureKind::Named)
        throw ParseError("Expected a named module capture after '$'", operands.variable.line, true);

    const auto type = parseLstring(source_, layout_, operands.target, options_, resolve_, comment_);
    if (type.modules.size() != 1 || !type.modules.front().arguments.values.empty() ||
        type.modules.front().capture || type.modules.front().insertion)
        throw ParseError("Expected a module class in '$' pattern", operands.target.line, true);
    return {*capture, type.modules.front().name};
}

std::vector<PatternArgumentNode> PatternParser::arguments(const LstringArguments& raw) const
{
    std::vector<PatternArgumentNode> result;
    result.reserve(raw.values.size());
    for (const auto& span : raw.values) result.push_back(parsePatternArgument(layout_, span, arguments_));
    for (std::size_t index = 0; index < result.size(); ++index) {
        const auto* capture = std::get_if<CaptureNode>(&result[index]);
        if (!capture) continue;
        const auto remaining = result.size() - index - 1;
        const auto* next = remaining ? std::get_if<CaptureNode>(&result[index + 1]) : nullptr;
        if ((capture->kind == CaptureKind::KeywordPack && remaining) ||
            (capture->kind == CaptureKind::PositionalPack && remaining &&
             (remaining != 1 || !next || next->kind != CaptureKind::KeywordPack))) {
            throw ParseError("Invalid syntax : invalid variable name '" +
                             std::string(capture->name.text(source_)) + "'", capture->name.line, true);
        }
    }
    return result;
}

} // namespace core::syntax
LPY_END_NAMESPACE
