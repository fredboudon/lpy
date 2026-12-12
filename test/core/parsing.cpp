// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/parsing/lexical.h"
#include "core/parsing/pattern.h"
#include "cpp/lpy_parser.h"
#include <cassert>

namespace syntax = LPY(core::syntax);

static void characterizeHostSyntax()
{
    const std::string source = R"model(int helper() {
    if (true) {
production:
        return 2;
    }
}
auto text = R"tag(
Axiom: Bad
)tag";
/* } */
Axiom: A(1)
production:
L < A(x) > R:
    obj.InLeftContext(A);
    auto text = "produce Bad"; // produce Bad
    produce B(helper() + x); /* tail */
)model";
    const auto doc = LPY(cpp::LpyParsing)::parseDocument(source);
    const auto& nodes = doc.tree.nodes;
    assert(nodes.size() == 4);
    assert(std::get<syntax::HostCodeNode>(nodes[0]).source.end == source.find("Axiom: A"));
    assert(std::get<syntax::DirectiveNode>(nodes[1]).argument.text(source) == "A(1)");
    assert(std::get<syntax::SectionNode>(nodes[2]).source.line == 12);
    const auto& rule = std::get<syntax::RuleNode>(nodes[3]);
    assert(rule.header.line == 13 && rule.patterns.predecessor.text(source) == "A(x)");
    assert(rule.code.nodes.size() == 3);
    const auto& operation = std::get<syntax::ProductionNode>(rule.code.nodes[1]);
    assert(operation.source.line == 16 && operation.source.text(source) == "produce B(helper() + x);");
    assert(operation.operand.text(source) == "B(helper() + x)");

    // Existing callers can supply raw metadata or an already masked layout.
    const std::string attributes = "module Leaf: scale = value(\"a,b)\"), base = Root\n";
    const auto raw = syntax::Parser(attributes, attributes).parse();
    const auto& metadata = std::get<syntax::ModuleNode>(raw.nodes.at(0)).metadata;
    assert(metadata.scale == "value(\"a,b)\")" && metadata.bases.at(0) == "Root");

    using DeclarationParser = syntax::ModuleDeclarations (*)(std::string_view, std::string_view,
                                                              char, bool, syntax::ModuleParameterParser);
    DeclarationParser parseDeclarations = syntax::parseModuleDeclarations;
    const std::string names = "Leaf # comment";
    assert(parseDeclarations(names, names, '\n', false, nullptr).modules.at(0).name == "Leaf");

    const std::string indented = "value = makestring([)\nAxiom: A(\n    2)\nproduction:\n"
                                 "A(x): produce B(x)\ndef helper():\n    return 3\n";
    const auto tree = syntax::Parser(indented, indented).parse({syntax::HostSyntax::Indented});
    assert(tree.nodes.size() == 6);
    assert(std::get<syntax::DirectiveNode>(tree.nodes[1]).argument.text(indented) == " A(\n    2)");
    assert(std::get<syntax::RuleNode>(tree.nodes[3]).source.line == 5);
    const auto& declaration = std::get<syntax::DirectiveNode>(tree.nodes[4]);
    assert(declaration.kind == syntax::Directive::None && declaration.source.line == 6);
    assert(std::get<syntax::HostCodeNode>(tree.nodes[5]).source.text(indented) == "    return 3\n");

    try {
        LPY(cpp::LpyParsing)::parseDocument("production:\nA:\n    // produce (\n    produce (B(1)\n");
        assert(false);
    } catch (const syntax::ParseError& error) {
        assert(error.line == 4 && std::string(error.what()) == "missing ')' at the end of produce");
    }
}

static void customHostSyntax()
{
    // Host blocks use angle brackets. A dot on its own line closes a rule.
    syntax::HostPolicy policy{"<", ">"};
    policy.comment = '!';
    policy.declaration = "fn";
    policy.continuation = '~';
    policy.terminator = '|';
    policy.ruleExtent = [](std::string_view text) {
        const auto close = text.find("\n.\n");
        if (close == text.npos) throw std::runtime_error("missing rule terminator");
        const auto length = close + 3;
        const auto lines = std::count(text.begin(), text.begin() + length, '\n');
        return syntax::RuleExtent{length, static_cast<std::size_t>(lines), {}};
    };
    syntax::ParseOptions options;
    options.policy = &policy;
    const auto scan = [](std::string_view source) {
        std::string layout(source);
        for (auto pos = layout.find('!'); pos != layout.npos; pos = layout.find('!', pos + 1)) {
            const auto end = syntax::lineEnd(source, pos);
            std::fill(layout.begin() + pos + 1, layout.begin() + end, ' ');
        }
        return layout;
    };
    const auto doc = syntax::parseDocument(
        "let x = <\nproduction:\n> ! <\nlet y = ~\nAxiom: Hidden\n"
        "module Leaf: scale = 2 ! ignore\nAxiom: Leaf ! comment\nproduction:\n"
        "Leaf:\nproduce Leaf| ! produce Bad\n.\nfn helper()\n", scan, options);
    const auto& nodes = doc.tree.nodes;
    assert(nodes.size() == 6);
    assert(std::get<syntax::ModuleNode>(nodes[1]).metadata.scale == "2");
    assert(std::get<syntax::DirectiveNode>(nodes[2]).argument.text(doc.source) == "Leaf");
    assert(std::get<syntax::SectionNode>(nodes[3]).source.line == 8);
    const auto& rule = std::get<syntax::RuleNode>(nodes[4]);
    const auto& produce = std::get<syntax::ProductionNode>(rule.code.nodes.at(1));
    assert(produce.operand.text(doc.source) == "Leaf" && produce.source.line == 10);
    assert(std::get<syntax::DirectiveNode>(nodes[5]).source.line == 12);

    // The host declaration keyword is fn. The Python keyword remains a rule name.
    const auto arrow = syntax::parseDocument("production:\ndef --> Leaf\n.\n", scan, options);
    const auto& successor = std::get<syntax::RuleNode>(arrow.tree.nodes.at(1));
    assert(successor.patterns.predecessor.text(arrow.source) == "def");
    assert(std::get<syntax::ProductionNode>(successor.code.nodes.at(0)).successor);

    const std::string symbols = "# ! comment\nY";
    syntax::LstringOptions lstring;
    lstring.comment = policy.comment;
    const auto parsed = syntax::parseLstring(symbols, symbols, {0, symbols.size(), 1}, lstring,
        [](syntax::SourceSpan) { return syntax::ModuleName{1}; });
    assert(parsed.modules.size() == 2 && parsed.modules[1].source.line == 2);

    try {
        syntax::parseDocument("production:\nLeaf:\nproduce Leaf|\n", scan, options);
        assert(false);
    } catch (const syntax::ParseError& error) {
        assert(error.line == 2 && std::string(error.what()) == "missing rule terminator");
    }
}

int main()
{
    characterizeHostSyntax();
    customHostSyntax();
    const std::string source = R"lpy(int helper() {
production:
    return 2;
}
module Branch(value): scale = helper()
int increment = 1;
module Tip = Branch
Axiom: Tip(2)
derivation length: 1
production:
Tip(value):
    produce Branch(value + increment)

endlsystem
int after = 3;
)lpy";
    const auto tree = syntax::Parser(source, source).parse();
    const auto& nodes = tree.nodes;
    assert(nodes.size() == 11);
    assert(std::get<syntax::HostCodeNode>(nodes[0]).source.text(source).find("production:") != std::string_view::npos);
    const auto& branch = std::get<syntax::ModuleNode>(nodes[1]);
    assert(branch.declarations.front().name == "Branch");
    assert(branch.declarations.front().parameterTypes.empty());
    assert(branch.metadata.scale == "helper()");
    assert(branch.source.line == 5);
    assert(std::get<syntax::HostCodeNode>(nodes[2]).source.text(source) == "int increment = 1;\n");
    assert(std::get<syntax::ModuleNode>(nodes[3]).declarations.front().alias == "Branch");
    assert(std::get<syntax::DirectiveNode>(nodes[4]).argument.text(source) == "Tip(2)");
    assert(std::get<syntax::NumericDirectiveNode>(nodes[5]).setting == syntax::NumericSetting::DerivationLength);
    assert(std::get<syntax::SectionNode>(nodes[6]).kind == syntax::RuleSection::Production);
    const auto& rule = std::get<syntax::RuleNode>(nodes[7]);
    assert(rule.header.text(source) == "Tip(value)");
    assert(rule.body.text(source) == "\n    produce Branch(value + increment)\n");
    assert(rule.source.line == 11);
    const auto& produce = std::get<syntax::ProductionNode>(rule.code.nodes.at(1));
    assert(produce.command == syntax::ProductionCommand::Produce);
    assert(produce.operand.text(source) == "Branch(value + increment)");
    assert(produce.source.line == 12);
    assert(std::get<syntax::HostCodeNode>(nodes[8]).trivia);
    assert(std::get<syntax::DirectiveNode>(nodes[9]).kind == syntax::Directive::EndLsystem);
    assert(std::get<syntax::HostCodeNode>(nodes[10]).source.text(source) == "int after = 3;\n");

    std::size_t next = 0;
    for (const auto& node : nodes) {
        const auto span = std::visit([](const auto& entry) { return entry.source; }, node);
        assert(span.begin == next);
        next = span.end;
    }
    assert(next == source.size());

    const auto typed = LPY(cpp::LpyParsing)::parseDocument(
        "module Segment(double length, Position pos, "
        "std::vector<std::pair<int, double>> samples, const Position* origin), Tip = Segment\n");
    const auto& declarations = std::get<syntax::ModuleNode>(typed.tree.nodes.front()).declarations;
    assert((declarations[0].parameters == std::vector<std::string>{"length", "pos", "samples", "origin"}));
    assert((declarations[0].parameterTypes == std::vector<std::string>{
        "double", "Position", "std::vector<std::pair<int, double>>", "const Position*"}));
    assert(declarations[1].alias == "Segment" && declarations[1].parameterTypes.empty());

    for (const auto* invalid : {"module Segment(double length, width)\n",
                                "module Segment(std::vector<int values)\n"}) {
        try {
            LPY(cpp::LpyParsing)::parseDocument(invalid);
            assert(false);
        } catch (const syntax::ParseError& error) {
            assert(error.line == 1);
        }
    }

    const std::string mixed = R"lpy(value = makestring(A(x))
if InLeftContext(A(left), captured) and InRightContext(B(right)):
    nproduce B(left)
    produce A(right)
)lpy";
    const auto body = syntax::Parser(mixed, mixed).code(
        {0, mixed.size(), 1}, syntax::HostSyntax::Indented, syntax::CodeScope::Rule);
    std::vector<std::string_view> operations;
    next = 0;
    for (const auto& node : body.nodes) {
        const auto span = std::visit([](const auto& entry) { return entry.source; }, node);
        assert(span.begin == next);
        next = span.end;
        if (const auto* operation = std::get_if<syntax::ProductionNode>(&node)) {
            operations.push_back(syntax::productionKeyword(operation->command));
        } else if (const auto* query = std::get_if<syntax::ContextQueryNode>(&node)) {
            operations.push_back(syntax::contextQueryKeyword(query->side));
            assert(query->source.line == 2);
            if (query->side == syntax::ContextSide::Left) {
                assert(query->pattern.text(mixed) == "A(left)");
                assert(query->captures && query->captures->text(mixed) == "captured");
            } else assert(!query->captures);
        }
    }
    assert(next == mixed.size());
    assert((operations == std::vector<std::string_view>{
        "makestring", "InLeftContext", "InRightContext", "nproduce", "produce"}));

    const std::string lstring = "Node(x, (a, b),\n [1, 2], \"x,y\") [B()] Alias(3)";
    auto layout = lstring;
    const auto quote = lstring.find('"');
    std::fill(layout.begin() + quote, layout.begin() + lstring.rfind('"') + 1, ' ');
    const auto resolve = [&](syntax::SourceSpan name) {
        const auto text = name.text(lstring);
        if (text.substr(0, 4) == "Node") return syntax::ModuleName{4};
        if (text.substr(0, 5) == "Alias") return syntax::ModuleName{5};
        return syntax::ModuleName{1};
    };
    const auto modules = syntax::parseLstring(lstring, layout, {0, lstring.size(), 1}, {}, resolve);
    assert(modules.modules.size() == 5);
    assert(modules.modules[0].name.text(lstring) == "Node");
    const auto& args = modules.modules[0].arguments;
    assert(!args.hasEmptyArgument && args.values.size() == 4);
    assert(args.values[0].text(lstring) == "x");
    assert(args.values[1].text(lstring) == "(a, b)");
    assert(args.values[2].text(lstring) == "[1, 2]" && args.values[2].line == 2);
    assert(args.values[3].text(lstring) == "\"x,y\"");
    assert(modules.modules[1].name.text(lstring) == "[");
    assert(modules.modules[2].argumentList && modules.modules[2].arguments.values.empty());
    assert(modules.modules[3].name.text(lstring) == "]");
    assert(modules.modules[4].name.text(lstring) == "Alias");
    assert(modules.modules[4].arguments.values[0].text(lstring) == "3");

    const std::string_view trailing = "value, ";
    const auto incomplete = syntax::parseLstringArguments(trailing, trailing, {0, trailing.size(), 1});
    assert(incomplete.hasEmptyArgument && incomplete.values.size() == 1);

    const std::string forward = "A(a) < B(b) << C(x if x < 3 and x >> 1) D > E(e):\n    produce F\n";
    const auto leftRule = syntax::Parser(forward, forward).rule(0, 7, syntax::HostSyntax::Indented);
    assert(leftRule.patterns.left->text(forward) == "A(a)");
    assert(leftRule.patterns.newLeft->text(forward) == "B(b)");
    assert(leftRule.patterns.predecessor.text(forward) == "C(x if x < 3 and x >> 1) D");
    assert(leftRule.patterns.predecessor.line == 7);
    assert(leftRule.patterns.right->text(forward) == "E(e)");
    assert(!leftRule.patterns.newRight);

    const std::string backward = "A(a) < B(b) >> C(c) > D(d) --> E(b)";
    const auto rightRule = syntax::Parser(backward, backward).rule(0, 1, syntax::HostSyntax::Indented);
    assert(rightRule.bodyKind == syntax::RuleBody::Successor);
    assert(rightRule.patterns.left->text(backward) == "A(a)");
    assert(rightRule.patterns.predecessor.text(backward) == "B(b)");
    assert(rightRule.patterns.newRight->text(backward) == "C(c)");
    assert(rightRule.patterns.right->text(backward) == "D(d)");
    assert(!rightRule.patterns.newLeft);

    const std::string_view nested = "or(A(a),x(or(B(b),C(c)), 2, 4))";
    const syntax::PatternParser parser(nested, nested, {},
        [&](syntax::SourceSpan name) { return syntax::ModuleName{name.text(nested).substr(0, 2) == "or" ? 2u : 1u}; },
        [&](syntax::SourceSpan name) {
            if (name.text(nested) == "or") return LPY(core::ModuleKind)::Alternative;
            if (name.text(nested) == "x") return LPY(core::ModuleKind)::Repetition;
            return LPY(core::ModuleKind)::Symbol;
        });
    const auto pattern = parser.parse({0, nested.size(), 8});
    const auto& choice = std::get<syntax::AlternativeNode>(pattern.terms.at(0).expression);
    assert(choice.choices.at(0).source.text(nested) == "A(a)");
    const auto& repeat = std::get<syntax::RepetitionNode>(choice.choices.at(1).terms.at(0).expression);
    assert(repeat.minimum->text(nested) == "2" && repeat.minimum->line == 8);
    assert(repeat.maximum->text(nested) == "4");
    const auto& inner = std::get<syntax::AlternativeNode>(repeat.pattern.terms.at(0).expression);
    assert(inner.choices.at(1).terms.at(0).module.name.text(nested) == "C");

    static_assert(syntax::isIdentifier("value_2") && !syntax::isIdentifier("2value"));
    static_assert(syntax::isVariableName(" **args", true) && !syntax::isVariableName("**args"));
    static_assert(syntax::isDecimalLiteral("-.25e+3") && !syntax::isDecimalLiteral("1e+"));

    const std::string arguments = "value if value > 2, -3, -, *args, **kw";
    const auto raw = syntax::parseLstringArguments(arguments, arguments, {0, arguments.size(), 9});
    const syntax::PatternParser argumentParser(arguments, arguments, {}, {}, {});
    const auto types = argumentParser.arguments(raw);
    const auto& constrained = std::get<syntax::CaptureNode>(types.at(0));
    assert(constrained.name.text(arguments) == "value");
    assert(constrained.constraint->expression.text(arguments) == "value > 2");
    assert(constrained.constraint->expression.line == 9);
    assert(std::get<syntax::FixedValueNode>(types.at(1)).expression.text(arguments) == "-3");
    assert(std::get<syntax::CaptureNode>(types.at(2)).kind == syntax::CaptureKind::Ignored);
    assert(std::get<syntax::CaptureNode>(types.at(3)).kind == syntax::CaptureKind::PositionalPack);
    assert(std::get<syntax::CaptureNode>(types.at(4)).kind == syntax::CaptureKind::KeywordPack);

    const std::string packed = "A(1, *args, x * 2,\n **values)";
    const auto production = syntax::parseLstring(packed, packed, {0, packed.size(), 4},
        {'\0', false, {}, true}, [](syntax::SourceSpan) { return syntax::ModuleName{1}; });
    const auto& unpacking = production.modules.at(0).arguments.unpacking;
    assert(unpacking.size() == 2);
    assert(unpacking[0].kind == syntax::UnpackKind::Positional && unpacking[0].operand.text(packed) == "args");
    assert(unpacking[1].kind == syntax::UnpackKind::Keywords && unpacking[1].operand.text(packed) == "values");
    assert(unpacking[1].operand.line == 5);

    const std::string capture = "$A(value if value != 0) $(other, B)";
    const syntax::PatternParser captureParser(capture, capture, {},
        [&](syntax::SourceSpan name) {
            return syntax::ModuleName{1, capture[name.begin] == '$' ? syntax::ModuleForm::Capture
                                                                  : syntax::ModuleForm::Plain};
        },
        [&](syntax::SourceSpan name) {
            return capture[name.begin] == '$' ? LPY(core::ModuleKind)::ModuleCapture : LPY(core::ModuleKind)::Symbol;
        });
    const auto captures = captureParser.parse({0, capture.size(), 1});
    const auto& shortCapture = std::get<syntax::ModuleCaptureNode>(captures.terms.at(0).expression);
    assert(shortCapture.target.text(capture) == "A" && shortCapture.variable.name.text(capture) == "value");
    assert(shortCapture.variable.constraint->expression.text(capture) == "value != 0");
    const auto& longCapture = std::get<syntax::ModuleCaptureNode>(captures.terms.at(1).expression);
    assert(longCapture.target.text(capture) == "B" && longCapture.variable.name.text(capture) == "other");

    const std::string insertion = "$value B $(items[0])";
    const auto inserted = syntax::parseLstring(insertion, insertion, {0, insertion.size(), 1}, {},
        [&](syntax::SourceSpan name) {
            return syntax::ModuleName{1, insertion[name.begin] == '$' ? syntax::ModuleForm::Insertion
                                                                    : syntax::ModuleForm::Plain};
        });
    assert(inserted.modules.at(0).insertion->expression.text(insertion) == "value");
    assert(!inserted.modules.at(1).insertion);
    assert(inserted.modules.at(2).insertion->expression.text(insertion) == "items[0]");

    const std::string iteratorPattern = "?I(cursor) A(value)";
    const syntax::PatternParser iteratorParser(iteratorPattern, iteratorPattern, {},
        [&](syntax::SourceSpan name) { return syntax::ModuleName{iteratorPattern[name.begin] == '?' ? 2u : 1u}; },
        [&](syntax::SourceSpan name) {
            return iteratorPattern[name.begin] == '?' ? LPY(core::ModuleKind)::IteratorCapture
                                                      : LPY(core::ModuleKind)::Symbol;
        });
    const auto iterator = iteratorParser.parse({0, iteratorPattern.size(), 12});
    const auto& cursor = std::get<syntax::IteratorCaptureNode>(iterator.terms.at(0).expression);
    assert(cursor.variable.name.text(iteratorPattern) == "cursor" && cursor.variable.name.line == 12);
    assert(iterator.terms.at(0).arguments.empty());
    assert(iterator.terms.at(1).module.name.text(iteratorPattern) == "A");

    const std::string filtered = "ignore: Gap +-\nproduction:\nA < B:\n    produce C\n"
                                 "consider: A C\nA < C:\n    produce D\nignore:\nA < D:\n    produce E\n";
    for (const auto host : {syntax::HostSyntax::Indented, syntax::HostSyntax::Braced}) {
        syntax::ParseOptions options;
        options.host = host;
        const auto nodes = syntax::Parser(filtered, filtered).parse(options).nodes;
        const auto& ignored = std::get<syntax::FilterNode>(nodes.at(0));
        assert(ignored.method == LPY(core::eIgnore) && ignored.modules.text(filtered) == "Gap +-");
        assert(std::get<syntax::RuleNode>(nodes.at(2)).filter == 0);
        const auto& considered = std::get<syntax::FilterNode>(nodes.at(3));
        assert(considered.method == LPY(core::eConsider) && considered.modules.text(filtered) == "A C");
        assert(std::get<syntax::RuleNode>(nodes.at(4)).filter == 1);
        assert(std::get<syntax::FilterNode>(nodes.at(5)).modules.text(filtered).empty());
        assert(!std::get<syntax::RuleNode>(nodes.at(6)).filter);
    }

    const std::string grouped = "production:\ngroup 1 + 1:\nA:\n    produce B\n"
                                "group 3:\nA:\n    produce C\nendgroup\nA:\n    produce D\n";
    for (const auto host : {syntax::HostSyntax::Indented, syntax::HostSyntax::Braced}) {
        syntax::ParseOptions options;
        options.host = host;
        const auto nodes = syntax::Parser(grouped, grouped).parse(options).nodes;
        const auto& group = std::get<syntax::GroupNode>(nodes.at(1));
        assert(group.expression.text(grouped) == "1 + 1" && group.expression.line == 2);
        assert(std::get<syntax::RuleNode>(nodes.at(2)).group == 0);
        assert(std::get<syntax::GroupNode>(nodes.at(3)).expression.text(grouped) == "3");
        assert(std::get<syntax::RuleNode>(nodes.at(4)).group == 1);
        assert(std::holds_alternative<syntax::EndGroupNode>(nodes.at(5)));
        assert(!std::get<syntax::RuleNode>(nodes.at(6)).group);
    }

    const std::string decomposition = "production:\nA:\n    produce B\n"
                                      "decomposition:\nmaximum depth: 1 + 1\nB:\n    produce C\n";
    for (const auto host : {syntax::HostSyntax::Indented, syntax::HostSyntax::Braced}) {
        syntax::ParseOptions options;
        options.host = host;
        const auto nodes = syntax::Parser(decomposition, decomposition).parse(options).nodes;
        assert(std::get<syntax::RuleNode>(nodes.at(1)).section == syntax::RuleSection::Production);
        assert(std::get<syntax::SectionNode>(nodes.at(2)).kind == syntax::RuleSection::Decomposition);
        const auto& depth = std::get<syntax::NumericDirectiveNode>(nodes.at(3));
        assert(depth.setting == syntax::NumericSetting::DecompositionDepth);
        assert(syntax::trim(depth.expression.text(decomposition)) == "1 + 1" && depth.expression.line == 5);
        assert(std::get<syntax::RuleNode>(nodes.at(4)).section == syntax::RuleSection::Decomposition);
    }
}
