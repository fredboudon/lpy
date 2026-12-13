# L-Py multilanguage roadmap

**Repository** [fredboudon/lpy](https://github.com/fredboudon/lpy) · **Target branch** `multilanguage` · **Historical reference** [0964271c](https://github.com/fredboudon/lpy/commit/0964271cd8852bf4cc637b9396e5e4128674535c)

## Start here

Give Codex this instruction from the repository root. Change the session number for subsequent runs.

> Read MULTILANGUAGE_ROADMAP.md and MULTILANGUAGE_PROGRESS.md if present. Execute session 1 only. Check the current working tree, implement the scoped changes, run the relevant tests and update the progress file. Preserve unrelated work. Stop at the session checkpoint. Do not commit, push, merge or rebase.

If no session is specified, resume the first unfinished session among 1–5. Run the separate master review only when requested. An explicit request to execute all five sessions overrides the intermediate stops. Keep the checkpoints.

**Acceptance test:** A developer can add a third host language, register its extension, parse a model, derive a parameterized tree and interpret it using the installed core. Adding that backend requires no changes to `src/cpp/core/` and no Python development environment.

| Session | Scope | Suggested model | Deliverable |
| --- | --- | --- | --- |
| 1 | Baseline, registration and build isolation | Sol, Medium | Custom loader and verified build boundaries |
| 2 | Parser and host syntax | Astra, High | Shared parser with replaceable host conventions |
| 3 | Lsystem, AxialTree and ownership | Sol, High | Explicit backend contract and lifetime tests |
| 4 | Third backend and regression tests | Sol, High | Standalone example and measured results |
| 5 | Independent review and documentation | Astra, High | Reviewed changes and backend tutorial |
| Separate | Compare master after stabilization | Astra, High | Integration plan |

Model choices are optional. Keep the scope of each session regardless of the model used.

## Working rules for Codex

- Read applicable repository instructions. Check the branch, HEAD, status and relevant diffs. The reference revision is a starting point. Verify every finding against the current checkout. If the branch differs, establish whether this is the intended worktree before editing. Never switch branches automatically.
- Preserve user edits and existing build directories. Do not reset, stash, clean, commit, push, merge or rebase without explicit approval.
- Implement and test the requested session. Reuse earlier results when the inputs are unchanged. Where the objective is already satisfied, record the evidence and skip redundant edits.
- Keep generic structures in `src/cpp/core/`, Python runtime code in `src/cpp/python/`, native C++ implementation in `src/cpp/cpp/` and bindings in `src/wrapper/`. Preserve public APIs, historical includes, existing models, diagnostics and source positions.
- Follow project conventions and the configured C++ standard. Prefer small extractions over rewrites. Avoid new dependencies and extra dispatch or allocation in matching and derivation loops without measured justification.
- Use incremental builds and focused tests during development. Save verbose logs outside tracked sources. Report concise results and relevant failures. When blocked, finish independent tasks and record the precise missing prerequisite.
- Checkpoint after each coherent change if the session may be interrupted. Keep the progress file short. Do not repeat the full repository audit each session.

## Session 1 — Establish the baseline and generalize loading

### Baseline

Record the starting SHA, pre-existing edits, available toolchain, build configuration and test commands. Inspect CMake presets, CI and existing build caches before configuring a new build. Run representative core, Python and native tests before editing. Capture a small repeatable performance baseline using `benchmarks/backend-performance/` if available. Preserve the commands, inputs, compiler flags and timing results for session 4.

Inspect generic headers, sources, exported targets and transitive dependencies for Python headers, Boost.Python, Python C API calls and language-specific assumptions. Classify findings as compile, link, runtime or syntax dependencies. Ignore incidental mentions in comments.

### Loader

Inspect `src/cpp/core/model_loader.h`, `core/parsing/model_language.{h,cpp}` under `src/cpp/`, both backend implementations of `lsystem.cpp` and `src/wrapper/lsystems_wrapper.cpp`.

At the reference revision the loader maps .lpy and .lcpp directly and uses built-in language names in diagnostics. Move those decisions into metadata supplied by the application or backend registrations. Reuse the current registry. Support a canonical name, extensions, loader and availability. Add aliases only if justified by actual callers.

- Preserve explicit `%language` precedence over extensions and legacy loading for both formats.
- Distinguish an unavailable known backend from an unknown language, including in Python-disabled builds.
- Define deterministic duplicate and extension-conflict behavior. A rejected registration must leave the registry usable.
- Preserve source lines and the last valid model on loading or compilation failure.

Extend `test/core/lsystem.cpp` and `test/test_model_language.py` with a custom loader, custom extension, conflicting header and suffix, duplicate registration, unavailable and unknown languages, failure recovery and source-line checks.

### Build boundaries

Inspect `CMakeLists.txt`, `src/cpp/CMakeLists.txt`, `src/wrapper/CMakeLists.txt`, `cmake/LPyConfig.cmake.in` and `test/core/minimal_backend/CMakeLists.txt`.

Use an isolated build directory. Adapt the following starting commands to the repository's actual options and dependencies.

```sh
cmake -S . -B build-no-python -DLPY_BUILD_PYTHON=OFF
cmake --build build-no-python
ctest --test-dir build-no-python --output-on-failure
```

Check test discovery and ensure assertions are enabled where required. Verify core and native builds, the Python-enabled configuration and an external consumer using an isolated install prefix. Inspect exported dependencies and link lines. A disabled option alone does not demonstrate independence from installed Python headers. State whether a genuinely Python-free environment was tested.

Investigate the Python target's dependency on the native backend and argument layouts. Preserve working native matching. Extract shared facilities only if their dependencies and tests support the change.

**Checkpoint:** Record build results, evidence for custom extension dispatch, remaining dependencies and the smallest parser tasks for session 2.

## Session 2 — Separate host syntax from the shared parser

Start with `src/cpp/core/parsing/syntax_tree.{h,cpp}`, `lexical.h`, `lpy_parser.{h,cpp}`, `lstring.{h,cpp}`, `pattern.{h,cpp}`, both backend versions of `lpy_parser.{h,cpp}` and `test/core/parsing.cpp`.

At the reference revision, inspect `isPythonDirective`, `pythonLpyOperandEnd`, recognition of Python function declarations and comments, and the `HostSyntax` distinction between braced and indented syntax. Trace both document parsers through AST construction and backend lowering.

1. Add characterization tests before moving behavior. Capture representative node kinds, original source spans, diagnostic locations and model outputs.
2. Identify which decisions belong to L-system grammar and which depend on host conventions. Retain shared algorithms for identical behavior.
3. Extend the existing parsing options or callbacks with the smallest host policy needed for comments, strings, escapes, block and expression boundaries, host declarations and embedded L-system operands.
4. Move Python and C++ conventions into the corresponding backend directories. Introduce `core/parsing/host_syntax.h` only if a shared interface warrants its own file.
5. Keep directives, sections, modules, contexts, productions, decomposition, interpretation, L-string structure and AST creation centralized. Keep expression evaluation and compilation in the backends.

Exercise multiline Python expressions, indentation, function definitions inside sections, C++ nested braces, comments, strings containing directive-like text, delimiters, contextual rules, embedded L-strings and malformed input. Add a small third-syntax fixture with a distinct comment or block rule. Compare against the characterization tests.

**Checkpoint:** Show how a new syntax is supplied without a language-name switch. Record any remaining host assumptions and their test coverage.

## Session 3 — Formalize execution and verify parameter ownership

### Lsystem

Inspect these files under `src/cpp/core/`:

- `lsystem.h`, `systemexecution.h`, `ruleexecution.h`, `lsysrule.h`
- `lsystembuilder.h`, `lsystembuildplan.h`, `lsyscontext.h`

Compare `src/cpp/python/lsystem.{h,cpp}`, `src/cpp/cpp/lsystem.{h,cpp}` and `test/core/minimal_backend/main.cpp`.

Preserve the current CRTP execution framework. Document the required signatures, ownership, failure semantics and optional hooks for argument construction and extraction, module creation, rule invocation and compatibility, model building, context management, lifecycle, cleanup, debugging and error propagation. Add focused compile-time checks where they improve diagnostics. Use only facilities supported by the project standard. Keep checks compatible with incomplete CRTP types.

Verify incompatible imports fail before mutating the destination. Move duplicated backend algorithms only when they have equivalent semantics and regression coverage.

### AxialTree

Inspect `src/cpp/core/{axialtree,axialsequence,axialtree_manip,module,moduleclass,parameterrecord,keywordarguments}.h`, `src/cpp/python/axialtree_io.{h,cpp}`, Python compatibility and iterator headers, and `src/wrapper/export_axialtree.cpp`.

Retain the shared `AxialSequence<ParamModule>` representation unless a reproducible limitation requires a change. Trace copying, moving, destruction, equality, extraction and conversion for native values and Python objects. Check interpreter and object lifetimes, reference ownership and unsupported mixed-backend operations. Keep Python conversions and representation in the backend or bindings.

Add tests for empty and nested trees, forward and backward insertion, concatenation, slicing, replacement, parameterized modules, nontrivial object lifetimes and rejected conversions. Exercise the existing core module, context, matching, rule and Lsystem suites plus relevant Python tests.

**Checkpoint:** Document the backend contract and provide evidence for ownership and failure guarantees. Identify any missing extension points before session 4.

## Session 4 — Prove extensibility and measure regressions

Extend `test/core/minimal_backend/` or create an adjacent standalone fixture. Record the starting core diff separately because earlier sessions may have uncommitted changes. Compare the core contents again at the end.

Implement a small synthetic backend with a custom identifier and extension, a distinct comment convention and a distinct expression or block convention. Reuse the shared parser, registry, model construction and execution engine. Limit evaluation to the operations needed by the fixture. Avoid a full language implementation.

Use this illustrative model or an equivalent accepted by the current grammar. The double brackets mark a synthetic expression in this example.

```text
%language: minimal
-- Test parameter propagation
module A(x)
module B(x)
Axiom: A(1)
production:
A(x) --> B([[x+1]])
B(x) --> A([[x*2]])
```

Verify the successive trees `A(1)`, `B(2)`, `A(4)`, `B(5)`. Include a deterministic interpretation check, extension-only loading, explicit selection and a malformed expression with the expected source location. Build a separate consumer against the installed `LPy::core` target alone.

If the fixture reveals a missing extension point, record the failing case, fix the generic limitation separately and repeat the demonstration from the revised core baseline. Report both changes honestly.

Run the relevant suites in `test/core/`, including parsing, lsystem, lsysrule, lsyscontext, module, moduleclass, matching, patternmodule, ruleindex and minimal_backend. Run `test/test_model_language.py`, relevant historical Python models and equivalent native/Python derivations. Check actual test counts and disabled tests.

Repeat the session 1 benchmarks under comparable conditions. Prioritize parsing, model loading, matching, parameter extraction, tree construction, derivation, homogeneous and mixed rules, and interpretation where benchmarks exist. Report repeated measurements and variability. Investigate reproducible slowdowns. Flag missing baselines explicitly.

**Checkpoint:** Provide the standalone build commands, exact fixture outputs, core diff comparison, regression counts and performance summary.

## Session 5 — Independent review and developer documentation

Review the complete scoped diff against the recorded baseline, separating pre-existing work. Look first for behavioral regressions, hidden Python dependencies, ownership mistakes, parser edge cases, backend compatibility and performance risks. Give each finding a file, location, impact and reproducer where possible. Fix confirmed in-scope defects and rerun affected tests.

Follow the existing documentation framework, preferably reStructuredText where established. Explain directory and target dependencies, AxialTree ownership, execution hooks, language registration, syntax policies, lowering, lifecycle, error handling and Python-free builds. Use the actual minimal backend as a tutorial. Verify code examples against the final implementation.

Report the baseline, changes by file, residual dependencies, build matrix, test results, measurements, unverified claims, integration risks and suggested logical commits. Do not create the commits.

### Completion checklist

- [ ] Core headers, build and installed consumer have verified Python independence.
- [ ] Native and Python models retain current behavior and diagnostics.
- [ ] Third-party registration works with explicit declarations and custom extensions.
- [ ] Host conventions can be supplied without modifying shared grammar.
- [ ] Execution requirements and parameter ownership are documented and tested.
- [ ] The standalone backend loads, derives and interprets a model against the unchanged core.
- [ ] Relevant tests and benchmarks have recorded outcomes.
- [ ] A developer can reproduce the example using the documentation.

Leave unchecked items open with a specific blocker or remaining task.

## Separate assignment — Review master integration

Run only when requested. Compare the current branch with the available `master` reference and record both SHAs and the merge base. Check whether the reference is current. Review [PR 51](https://github.com/fredboudon/lpy/pull/51) and related changes in rule parsing, Lark compatibility, lexical tokens, syntax verification, source locations and transactional model installation.

Classify changes as already present, equivalent, missing or conflicting. Provide a file-level integration sequence and regression tests. This assignment is read-only. Obtain explicit authorization before porting changes, merging or rebasing.

## Progress file template

Create `MULTILANGUAGE_PROGRESS.md` on the first implementation run. Keep the original baseline and replace stale details with current evidence. Use the following headings.

```markdown
# L-Py multilanguage progress

## Baseline
- Branch, SHA, pre-existing edits and build environments
- Reference test and benchmark commands and results

## Session status
| Session | State | Evidence or blocker |
| --- | --- | --- |
| 1 | Pending | |
| 2 | Pending | |
| 3 | Pending | |
| 4 | Pending | |
| 5 | Pending | |

## Decisions and changed files
- Record the reason for each important boundary or compatibility choice.

## Verification
- Commands, configuration, passed/failed/skipped counts and measurements.
- Distinguish baseline failures, new regressions and untested configurations.

## Resume here
- Next scoped task, files to inspect and unresolved blockers.
```
