"""Replay tokens emitted by LPy's C++ parser through the Lark grammars."""

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from lark import Lark, Token, UnexpectedInput

from check_lpy_grammars import ROOT, STARTS


LOAD_MODEL = """
import sys
sys.modules['lark'] = None
from openalea.lpy import Lsystem
Lsystem(sys.argv[1])
print('LPY_MODEL_LOADED', flush=True)
"""


def load_example(filename, workspace, trace, timeout):
    env = dict(os.environ, LPY_PARSER_TRACE=str(trace))
    env.setdefault("QT_QPA_PLATFORM", "offscreen")
    env.setdefault("MPLBACKEND", "Agg")
    try:
        result = subprocess.run(
            [sys.executable, "-c", LOAD_MODEL, str(filename)],
            cwd=filename.parent, env=env, timeout=timeout,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace",
        )
    except subprocess.TimeoutExpired:
        load_error = f"timed out after {timeout} seconds"
    else:
        load_error = None
        if result.returncode or "LPY_MODEL_LOADED" not in result.stdout.splitlines():
            lines = result.stdout.strip().splitlines()
            load_error = lines[-1] if lines else f"exit code {result.returncode}"
    return str(filename.relative_to(workspace)), trace, load_error


def compare_trace(path, trace, module_grammar, body_grammar, counts):
    if not trace.exists():
        return
    counts["traced examples"] += 1
    literals = {
        terminal.pattern.value: terminal.name for terminal in body_grammar.terminals
        if terminal.pattern.type == "str"
    }
    with trace.open(encoding="ascii") as records:
        for record in records:
            start, line, tokens, actions = record.rstrip("\n").split("\t")
            counts[start] += 1
            expected = actions.split()
            body = start == "construct"
            parser = (body_grammar.parse_interactive() if body
                      else module_grammar.parse_interactive(start=start))
            try:
                for token in tokens.split():
                    parser.feed_token(Token(literals.get(token, token) if body else token, token))
                tree = parser.feed_eof()
                actual = [str(child.data) for child in tree.children]
            except UnexpectedInput:
                actual = None
            if actual != expected:
                where = f"{path}:{line}" if int(line) > 0 else path
                print(f"{where}: {start} [{tokens.strip()}]: C++ {expected}, Lark {actual}")
                counts["mismatches"] += 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("examples", nargs="*", help="Paths relative to the repository root")
    parser.add_argument("--jobs", type=int, default=8)
    parser.add_argument("--timeout", type=int, default=30, help="Seconds per example")
    args = parser.parse_args()

    tracked = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT).decode().split("\0")[:-1]
    tracked_names = set(tracked)
    examples = args.examples or [
        name for name in tracked if name.endswith(".lpy") and name.split("/")[0] in {"doc", "models", "share"}
    ]
    if any(name not in tracked_names or not name.endswith(".lpy") for name in examples):
        parser.error("Examples must be tracked .lpy files")
    grammars = ROOT / "doc" / "user"
    modules = Lark.open(grammars / "module_string.lark", parser="lalr", start=STARTS)
    body = Lark.open(grammars / "rule_body.lark", parser="lalr", keep_all_tokens=True)
    counts = Counter()
    with TemporaryDirectory(prefix="lpy-example-tokens-") as directory:
        workspace = Path(directory) / "repository"
        # Model loading can execute initialization code and use relative assets.
        for name in tracked:
            source = ROOT / name
            if source.is_file():
                target = workspace / name
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(source, target)
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            jobs = [
                pool.submit(load_example, workspace / name, workspace,
                            Path(directory) / f"{index}.tokens", args.timeout)
                for index, name in enumerate(examples)
            ]
            for job in jobs:
                path, trace, load_error = job.result()
                compare_trace(path, trace, modules, body, counts)
                if load_error:
                    counts["load failures"] += 1
                    print(f"{path}: model load failed: {load_error}")
    print(f"{len(examples)} examples, {counts['traced examples']} with traces, "
          f"{counts['load failures']} load failures")
    for start in [*STARTS, "construct", "mismatches"]:
        print(f"{start}: {counts[start]}")
    if not any(counts[start] for start in [*STARTS, "construct"]):
        print("No trace produced. Rebuild and use the instrumented LPy kernel.", file=sys.stderr)
        return 1
    return int(bool(counts["mismatches"]))


if __name__ == "__main__":
    sys.exit(main())
