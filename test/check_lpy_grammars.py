"""Verify or regenerate the checked-in C++ tables for the LPy grammars."""

import argparse
import json
from collections import Counter
from pathlib import Path
import re
import subprocess
import sys

from lark import Lark, Token, UnexpectedInput


ROOT = Path(__file__).resolve().parents[1]
STARTS = ["production_string", "pattern_string"]


def cpp_name(name):
    return "".join(word.capitalize() for word in name.split("_"))


def generate_keyword_table(grammar, production, macro):
    lines = []
    patterns = {terminal.name: terminal.pattern for terminal in grammar.terminals}
    for rule in grammar.rules:
        if rule.origin.name == production:
            keyword, payload = rule.expansion
            pattern = patterns[keyword.name]
            literal = pattern.value
            if pattern.type != "str":
                # C++ applies this boundary separately when scanning the keyword.
                match = re.fullmatch(r"(%?[A-Za-z]+(?:\\? [A-Za-z]+)*)\(\?!\[A-Za-z0-9\]\)", literal)
                if not match:
                    raise ValueError(f"Unsupported keyword pattern: {literal!r}")
                literal = match[1].replace(r"\ ", " ")
            lines.append(
                f"{macro}({cpp_name(rule.alias)}, {json.dumps(literal)}, "
                f"{cpp_name(payload.name)})"
            )
    return lines


def generate_directive_table(grammar):
    return generate_keyword_table(grammar, "directive", "LPY_DIRECTIVE")


def generate_rule_body_table(grammar):
    return generate_keyword_table(grammar, "construct", "LPY_RULE_BODY")


DECLARATION = re.compile(r"^[ \t]*module(?=[ \t(]|$)(.*)$")
PUNCTUATION = {
    "COMMA": "ModuleListSeparator",
    "COLON": "ModuleAttributesMarker",
    "EQUAL": "ModuleAssignment",
    "OPEN_PAREN": "ModuleParametersBegin",
    "CLOSE_PAREN": "ModuleParametersEnd",
}


def generate_module_declaration_table(grammar):
    lines = []
    terminals = {terminal.name: terminal.pattern.value for terminal in grammar.terminals}
    for terminal, name in PUNCTUATION.items():
        literal = terminals[terminal]
        if len(literal) != 1:
            raise ValueError(f"{terminal} must be a single character")
        value = json.dumps(literal)[1:-1]
        if value == "'":
            value = r"\'"
        lines.append(f"constexpr char {name} = '{value}';")
    suffixes = [rule.expansion[0].name for rule in grammar.rules if rule.origin.name == "suffix"]
    starts = {
        rule.origin.name: PUNCTUATION[rule.expansion[0].name]
        for rule in grammar.rules if rule.origin.name in suffixes
    }
    lines.extend([
        "",
        "enum class ModuleSuffix { None, " + ", ".join(name.capitalize() for name in suffixes) + " };",
        "",
        "constexpr ModuleSuffix moduleSuffix(char marker)",
        "{",
        "    switch (marker) {",
    ])
    lines.extend(f"    case {starts[name]}: return ModuleSuffix::{name.capitalize()};" for name in suffixes)
    lines.extend(["    default: return ModuleSuffix::None;", "    }", "}"])
    return lines


def generate_module_string_table(grammar):
    kinds = {"MODULE": "Module", "GET_MODULE": "GetModule", "SURFACE": "Surface"}
    suffixes = {
        (): "End",
        ("arguments",): "Arguments",
        ("VARIABLE",): "Other",
        ("captured_module",): "Other",
        ("SURFACE_LABEL",): "Other",
        ("SURFACE_LABEL", "arguments"): "Other",
    }
    entries = {}
    for rule in grammar.rules:
        if rule.origin.name not in {"production_module", "pattern_module"}:
            continue
        kind, *suffix = (symbol.name for symbol in rule.expansion)
        mode = "Production" if rule.origin.name == "production_module" else "Pattern"
        key = (mode, kinds[kind], suffixes[tuple(suffix)])
        action = "".join(word.capitalize() for word in rule.alias.split("_"))
        if entries.setdefault(key, action) != action:
            raise ValueError(f"Ambiguous module string action for {key}")

    lines = []
    # A bare ordinary module can also be followed by the next module.
    for mode in ("Production", "Pattern"):
        entries.setdefault((mode, "Module", "Other"), entries[mode, "Module", "End"])
        lines.append(f"    {{ // {mode}")
        for kind in kinds.values():
            actions = (entries[mode, kind, suffix] for suffix in ("End", "Arguments", "Other"))
            lines.append("        {" + ", ".join(f"ModuleSyntax::{action}" for action in actions) + "},")
        lines.append("    },")
    return lines


def check_token_streams(grammar):
    for mode, tokens, actions in [
        ("production_string", ["MODULE", "ARGUMENTS", "GET_MODULE", "VARIABLE"], ["with_arguments", "variable"]),
        ("pattern_string", ["GET_MODULE", "CAPTURED_MODULE", "MODULE"], ["capture", "bare"]),
        ("pattern_string", ["SURFACE", "SURFACE_LABEL", "ARGUMENTS"], ["surface"]),
        ("production_string", ["SURFACE", "ARGUMENTS", "MODULE"], ["with_arguments", "bare"]),
        ("pattern_string", [], []),
    ]:
        parser = grammar.parse_interactive(start=mode)
        for token in tokens:
            parser.feed_token(Token(token, token))
        actual = [str(module.data) for module in parser.feed_eof().children]
        if actual != actions:
            raise ValueError(f"{mode}: {tokens} produced {actual}, expected {actions}")


SECTION = re.compile(r"(production|decomposition|homomorphism|interpretation)\b")
END_SECTION = re.compile(r"(endlsystem|def)\b")
DIRECTIVE = re.compile(r"(endgroup|group|consider|ignore|derivation length|maximum depth)\b")


def rule_lines(source):
    """Yield candidate header lines without evaluating the model's Python."""
    in_rules = False
    for lineno, line in enumerate(source.splitlines(), 1):
        if line.startswith("###### INITIALISATION ######"):
            break
        if not line or line[0].isspace() or line.startswith("#"):
            continue
        if SECTION.match(line):
            in_rules = True
        elif END_SECTION.match(line) or line.strip() in {"'''", '"""'}:
            in_rules = False
        elif in_rules and not DIRECTIVE.match(line):
            yield lineno, line


HEADER_FIELDS = {
    "left_context": "leftContext",
    "new_left_context": "newLeftContext",
    "predecessor": "predecessor",
    "new_right_context": "newRightContext",
    "right_context": "rightContext",
}


def generate_rule_header_table(grammar):
    """Expand the context productions into separator sequences and field bindings."""
    literals = {terminal.name: terminal.pattern.value for terminal in grammar.terminals}
    fields = {
        rule.origin.name: rule.expansion
        for rule in grammar.rules
        if rule.origin.name in HEADER_FIELDS
    }
    lines = []
    productions = {
        rule.expansion[0].name for rule in grammar.rules if rule.origin.name == "rule_header"
    }
    for rule in grammar.rules:
        if rule.origin.name not in productions:
            continue
        separators = []
        bindings = []
        for field in rule.expansion:
            for symbol in fields[field.name]:
                if symbol.is_term:
                    separators.append(f'"{literals[symbol.name]}"')
                elif symbol.name == "pattern":
                    bindings.append(f"&RuleHeader::{HEADER_FIELDS[field.name]}")
                else:
                    raise ValueError(f"Unexpected rule-header symbol: {symbol.name}")
        lines.append("    {{" + ", ".join(separators) + "}, {" + ", ".join(bindings) + "}},")
    return lines


def check_rule_headers(grammar, sources):
    forms = Counter()
    terminators = Counter()
    failures = 0
    files_with_headers = set()
    for name in sources:
        source = (ROOT / name).read_text(encoding="utf-8-sig", errors="surrogateescape")
        for lineno, line in rule_lines(source):
            try:
                parsed = grammar.parse(line)
            except UnexpectedInput as error:
                print(f"{name}:{lineno}:{error.column}: {line}", file=sys.stderr)
                failures += 1
                continue
            form, terminator = parsed.children[0].children
            files_with_headers.add(name)
            forms[str(form.data)] += 1
            terminators[str(terminator.data)] += 1

    print(f"{sum(forms.values())} headers accepted in {len(files_with_headers)} files "
          f"({len(sources)} tracked LPy files scanned)")
    print("Context forms:", dict(sorted(forms.items())))
    print("Terminators:", dict(sorted(terminators.items())))
    print(f"{failures} candidates rejected")
    return int(failures != 0 or not forms)


def check_module_declarations(grammar, sources):
    accepted = rejected = 0
    for name in sources:
        source = (ROOT / name).read_text(encoding="utf-8-sig", errors="surrogateescape")
        for lineno, line in enumerate(source.splitlines(), 1):
            match = DECLARATION.match(line)
            if match is None:
                continue
            try:
                grammar.parse(match[1])
                accepted += 1
            except UnexpectedInput as error:
                print(f"{name}:{lineno}: {error}", file=sys.stderr)
                rejected += 1
    print(f"{accepted} module declaration lines accepted, {rejected} rejected in {len(sources)} files")
    return int(rejected != 0 or accepted == 0)


# Grammar stem, generated table, generator, and optional corpus or token check.
GRAMMARS = {
    "lsystem_directives": ("lsystem_directives.inc", generate_directive_table, None),
    "module_declaration": ("module_declaration_syntax.inc", generate_module_declaration_table, check_module_declarations),
    "module_string": ("module_string_syntax.inc", generate_module_string_table, check_token_streams),
    "rule_body": ("rule_body_syntax.inc", generate_rule_body_table, None),
    "rule_header": ("rule_header_productions.inc", generate_rule_header_table, check_rule_headers),
}


def tracked_sources():
    names = subprocess.check_output(["git", "ls-files", "-z", "*.lpy"], cwd=ROOT)
    return names.decode().split("\0")[:-1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true", help="Regenerate the selected tables.")
    parser.add_argument("--grammar", choices=GRAMMARS, action="append",
                        help="Select a grammar. Repeat to select several. Default: all five.")
    options = parser.parse_args()
    selected = tuple(dict.fromkeys(options.grammar or GRAMMARS))
    sources = tracked_sources() if {"rule_header", "module_declaration"}.intersection(selected) else []
    generated = {}
    failed = False

    for name in selected:
        target, generate, check = GRAMMARS[name]
        path = Path("doc/user") / f"{name}.lark"
        if name == "module_string":
            grammar = Lark.open(ROOT / path, parser="lalr", start=STARTS)
            check(grammar)
        else:
            grammar = Lark.open(ROOT / path, parser="earley", keep_all_tokens=True)
            if check:
                failed |= bool(check(grammar, sources))

        lines = [f"// Generated from {path.as_posix()} by test/check_lpy_grammars.py.", *generate(grammar)]
        table = ROOT / "src/cpp" / target
        generated[table] = "\n".join(lines) + "\n"
        if not options.write:
            if not table.is_file() or table.read_text(encoding="utf-8") != generated[table]:
                print(f"{target} is missing or stale. Run with --write to regenerate it.", file=sys.stderr)
                failed = True
            else:
                print(f"{name}: C++ table verified")

    if options.write and not failed:
        for table, contents in generated.items():
            table.write_text(contents, encoding="utf-8")
            print(f"{table.name}: regenerated")
    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
