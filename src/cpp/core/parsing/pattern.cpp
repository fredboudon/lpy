// SPDX-License-Identifier: GPL-2.0-or-later
#include "pattern.h"

LPY_BEGIN_NAMESPACE
namespace core::syntax {

PatternParser::PatternParser(std::string_view source, std::string_view layout, LstringOptions options,
                             ModuleResolver resolve, ResolvePatternOperator classify, LstringComment comment)
    : source_(source), layout_(layout), options_(std::move(options)), resolve_(std::move(resolve)),
      classify_(std::move(classify)), comment_(std::move(comment))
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
        auto nested = expression(classify_(module.name), module.arguments, module.source.line);
        pattern.terms.push_back({std::move(module), std::move(nested)});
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
    default:
        return {};
    }
}

} // namespace core::syntax
LPY_END_NAMESPACE
