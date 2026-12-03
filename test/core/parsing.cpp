// SPDX-License-Identifier: GPL-2.0-or-later
#include "core/parsing/syntax_tree.h"
#include <cassert>

namespace syntax = LPY(core::syntax);

int main()
{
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
    assert(branch.metadata.scale == "helper()");
    assert(branch.source.line == 5);
    assert(std::get<syntax::HostCodeNode>(nodes[2]).source.text(source) == "int increment = 1;\n");
    assert(std::get<syntax::ModuleNode>(nodes[3]).declarations.front().alias == "Branch");
    assert(std::get<syntax::DirectiveNode>(nodes[4]).argument.text(source) == "Tip(2)");
    assert(std::get<syntax::DirectiveNode>(nodes[5]).kind == syntax::Directive::DerivationLength);
    assert(std::get<syntax::DirectiveNode>(nodes[6]).kind == syntax::Directive::Production);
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
}
