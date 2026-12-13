# L-Py multilanguage progress

See the [multilanguage roadmap](MULTILANGUAGE_ROADMAP.md) for session scopes and checkpoints. Commit `84ddbd9` records the original session 1 progress report.

## Baseline
- `multilanguage` at `bcb40aaf6b4220123b07357dea0a1532ce92cc50`. No tracked changes. Untracked roadmap, `benchmarks/backend-performance/parameter-handle/` and `doc/rapport-factorisation-backends.md` preserved.
- macOS arm64, Apple Clang 21, C++17 Release `-O2 -DNDEBUG`, CMake 4.1.2, Ninja 1.13.1. Miniforge `plantgl-devel` with Python 3.12.11, PlantGL, Qt5, Boost 1.84. No presets. Followed backend CI in fresh directories, leaving the old Ninja cache untouched.
- CTest OFF 2/2, ON 3/3. Manually compiled seven other native suites with `-UNDEBUG`, six passed. Matching aborted on the obsolete bad_cast expectation. Focused pytest 24 passed, 268 deselected (`-k 'model_language or preserves_model_on_failed_reload or python_host_keeps_imported'` on the two files below).

Benchmark medians in ms before edits, seven batches except three native loads. Generated models used the default C++17 shared-library flags with no optimization flag. Derived and interpreted fingerprints matched across hosts.

| Model | Iterations | Backend | Load | Derive | Interpret |
| --- | ---: | --- | ---: | ---: | ---: |
| ex_lsystem5-40 | 3 | Python | 0.60428 | 0.11328 | 0.18761 |
| ex_lsystem5-40 | 3 | C++ | 700.87171 | 0.18321 | 0.20122 |
| ex_vonkoch | 7 | Python | 0.40255 | 6.14510 | 14.32538 |
| ex_vonkoch | 7 | C++ | 725.03304 | 11.40146 | 14.22046 |

Use the staged ON package at `$D/python-current` and symlink `$D/build-current` to `ON`. The harness times direct backend constructors. No isolated parser, registry, matching or mixed-rule microbenchmarks were taken.

```sh
python benchmarks/backend-performance/run.py --envdir "$D" --current-only --model benchmarks/backend-performance/models/ex_lsystem5-40.lpy --model share/examples/ex_vonkoch.lpy --output "$D/baseline.json"
python benchmarks/backend-performance/run.py --envdir "$D" --current-only --model share/examples/ex_vonkoch.lpy --iterations 7 --output "$D/koch.json"
```

## Session status
| Session | State | Evidence or blocker |
| --- | --- | --- |
| 1 | Reviewed | Backend registration in `d406cf2`, native CTest coverage in `83f9cf4` |
| 2 | Reviewed | Characterization `d0d08b3`, shared parser and fixture `3a02b76`, backend policies `1489fb2` |
| 3 | Reviewed | CRTP contract, parameter ownership regressions and both Python crashes fixed |
| 4 | Complete | Installed-core fixture, source diagnostics and repeat measurements |
| 5 | Reviewed | Three defects fixed, installed-core tutorial and Koch comparison below |

## Decisions and changed files
- `src/cpp/core/model_loader.h` stores a canonical identifier, case-sensitive final suffixes and a callable. Explicit declarations win. An empty callable is reserved for `registerUnavailable`. Duplicate names or suffixes reject the whole registration. No alias callers found. The existing header scanner already blanks the declaration in place.
- Both backend `lsystem.h` files supply optional `modelExtensions`. Existing wrapper registrations inherit these. The native embed example explicitly reserves Python and .lpy without including Python. Applications must declare unavailable languages they want recognized.
- `test/core/lsystem.cpp` and `test/test_model_language.py` cover custom .custom/.alt dispatch, conflicting headers, CRLF offsets, errors and recovery. `test/core/CMakeLists.txt` discovers seven additional native suites. `matching.cpp` checks the existing invalid_argument conversion diagnostic. No matching implementation changes.

### Session 2
- Started at `fbdbe8105ef9096c439f77d51fac8db9e5b1a16b` with no tracked edits. Preserved the two untracked paths. Added characterization tests in `test/core/parsing.cpp` and `test/test_cpp_bindings.py` before editing the parser. Both example models derive `B(5)`.
- Each backend's `lpy_parser.cpp` supplies its layout scanner and a `HostPolicy` for document and embedded code parsing. In `core/parsing/syntax_tree.{h,cpp}`, set `ParseOptions::policy` and pass the options to `parseDocument`. The policy must outlive the call. No language registration or language-name switch is required. The shared parser retains AST construction, sections, contexts, productions and operand scanning.
- `customHostSyntax()` demonstrates angle-bracket blocks, `!` comments, `~` continuation, `fn` declarations, a pipe terminator and a rule extent callback ending at a standalone dot. `lexical.h`, `lpy_parser.{h,cpp}` and `lstring.{h,cpp}` support operator checks, raw attribute token scanning and comment markers. Tests cover CRLF, escaped and raw strings, multiline operands, context queries, source spans and malformed input.
- Compatibility limits remain. The original `HostSyntax` enum selects frozen defaults in `core/parsing/legacy_syntax.h`, including `def` and C++ qualification operators. The active backends supply explicit policies. Keep the compatibility tests when changing either path. The options structs gained fields, so rebuild C++ consumers. Binary compatibility was not tested. Extended directives still group the historical multiline and permissive directive forms. Both backends accept `#` after module declarations. Legacy raw helpers retain hash comments and single/triple quoting. The pre-dispatch language header scanner still knows `#`, `//` and preprocessor words. Pattern constraints and argument delimiters are shared grammar. No execution or ownership changes.

## Verification
- Session 1 review on 2026-12-12 confirmed that the eight implementation and test files match the scope. The implementation commits excluded all three pre-existing untracked paths. Incremental builds were current. Reruns passed 9/9 OFF, 10/10 ON, both installed consumers, the standalone registration check and 42 focused pytest cases. The separate ruleindex failure remains open.
- Logs, scripts and raw samples are temporary under `D=/private/tmp/lpy-s1.5mL8nT`. Used `CONDA_PREFIX=$HOME/Develop/miniforge3/envs/plantgl-devel`, its bin on PATH, `QT_QPA_PLATFORM=offscreen` and `SDKROOT=/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk`. The default Command Line Tools SDK failed linking on arm64e.x1.
- For `mode=OFF` and `ON` ran `cmake -S . -B "$D/$mode" -G Ninja -DCMAKE_OSX_SYSROOT="$SDKROOT" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$CONDA_PREFIX" -DBUILD_TESTING=ON -DLPY_BUILD_PYTHON=$mode`, adding `-DPython3_EXECUTABLE="$CONDA_PREFIX/bin/python"` for ON. Ran `cmake --build "$D/$mode" -j10` and `ctest -j8 --test-dir "$D/$mode" --output-on-failure --no-tests=error`. OFF 9/9, ON 10/10, zero disabled or skipped. Compile commands show -UNDEBUG after -DNDEBUG for assert suites. Minimal backend uses runtime checks.
- Staged the freshly built kernel with `test/cembedding/test_cembedding.py::stage_python_package`. `PYTHONPATH="$D/python-current" python -m pytest -q test/test_model_language.py test/test_cpp_bindings.py -k 'model_language or preserves_model_on_failed_reload or python_host or mixed or native_rule or cpp_patterns or compile_errors'` passed 42, 252 deselected, one context warning. Full Python suite untested.
- `cmake --install "$D/OFF" --prefix "$D/sdk"`. Configured `test/core/minimal_backend` and `$D/sdk/share/lpy/examples/lcpp/embed` separately with Ninja Release, same SDK, `-DCMAKE_PREFIX_PATH="$D/sdk;$CONDA_PREFIX" -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE`. Built and ran CTest, 1/1 each. Embed printed `Result(42)`. A temporary core-only consumer also read a real .custom file and accepted legacy name-only registrations.
- Compile and link audit found no Python headers, C API, Boost.Python or Python library in core/native sources, Ninja dependencies or link lines. Installed LPy::core exposes PlantGL, with Threads private. LPy::cpp exposes core and Boost headers, with Qt Core private. Package discovery still requires Qt and Boost. Native SDK also ships optional Python headers. `otool -L` and dyld load traces showed no Python runtime in the consumers. **Python was installed** in the dependency prefix. No genuinely Python-free machine was tested.
- Python links native for rule compatibility, parallel-source checks and native argument conversions in `python/{lsystem.cpp,matching.cpp,nativevalues.h}`. Kept this boundary and the wrapper links. Syntax dependencies remain in the shared parser and header comment scanner.
- **Separate baseline failure**. The previously undiscovered `test/core/ruleindex.cpp` segfaults in ParametricProduction::generate during copy_python_subsystem on both the original SHA (git archive) and this build. Reproduce by adding an executable for ruleindex.cpp linked to `lpy Python3::Python` with `-UNDEBUG`, then run with the staged package on PYTHONPATH. It was outside CTest in session 1. Session 3 fixes it below. See `$D/orig.sh` and `$D/ref.log`.

### Session 2
- Reused the Release builds and staging procedure above. Before extraction, native parsing passed and both new host output tests passed. After extraction, CTest OFF 9/9 and ON 10/10 passed, none disabled or skipped. The third syntax fixture also passed as a separate C++17 executable linked only to `lpy-core` plus system libraries.
- The following selection passed on both the updated build and the saved `bcb40aa` reference (parser files identical to `fbdbe81`). Each run had 100 passed, 213 deselected, 21 warnings. Logs in `$D/s2e.log`, `$D/s2pytest.log`, `$D/s2ref-final.log`. Full Python suite untested.

```sh
PYTHONPATH="$D/python-current" python -m pytest -q test/test_parsing.py test/test_model_language.py test/test_module_core.py test/test_cpp_bindings.py -k 'test_parsing or test_model_language or test_module_core or host_boundaries or unterminated_python or parsing_from_code or indented_rules or multiline or nproduce or makestring or context_quer or module_declarations or module_metadata or nested_alternatives or pattern_argument or filters_follow or group_directive or rule_groups or numeric_directives'
```

- Fixed two regressions during extraction. The C++ module declaration test caught trailing hash comments. Raw Python module attributes now retain the original unterminated-string error on the declaration line. On both reference and updated builds, calling `lpy.Lsystem().setCode(...)` on a temporary with an unterminated attribute can abort in the destructor during exception propagation. The diagnostic test holds a named system alive. Session 3 fixes it below.

- Review on 2026-12-13 restored the five-argument `parseModuleDeclarations` overload and quoted attributes for legacy braced callers with raw input. The original build passed the expanded C++ characterization and four Python cases. The final Release builds passed CTest OFF 9/9 and ON 10/10 and the same 100 pytest cases (213 deselected, 21 warnings). The strengthened fixture treats `def` as a rule name and `#` as a module. It passed in both rebuilt parsing executables and independently with only `lpy-core` and system libraries. Logs in `$D/s2check.log`, `$D/review2.log` and `$D/s2pytest.log`.

### Session 3 decisions and changes

- Started at `597ffefa063b50acc37d39d09beeef81631d2c75` on `multilanguage`. Preserved the two pre-existing untracked paths. Reused the loader and CTest setup from session 1 and the explicit parser policies and diagnostics from session 2.
- [Backend execution contract](doc/backend-execution-contract.md) specifies the CRTP hooks, matching and argument layouts, model construction and rollback, lifecycle, debugger callbacks, and rule and parameter ownership. `Lsystem` keeps generic rewriting and storage, `RuleExecution` keeps typed matching and invocation, and `SystemExecution` keeps host adaptation. C++17 assertions check the rule base and the context, module and turtle adapter return types after CRTP instantiation. Typed registration and the builder share one checked clone path. Imports validate every rule kind before appending, and Python's explicit context import applies bindings after rule validation. The rewrite loop was unchanged.
- **Fixed: segfault in `copy_python_subsystem()`.** The crash was a missing owner. A copied Python rule retained its callable, whose generated code referenced successor templates by numeric ID. Destroying the source released its context's owning references and left null slots in the production registry. `get_production` returned a null pointer for an in-range empty slot, and `generate` dereferenced it. Rules now retain the compilation's shared template list. Context reset drops its share, and vacant registry entries raise an error. The Python-enabled CTest `lpy_ruleindex` separately covers `copy_python_subsystem()`, self-import and lookup of a released ID. `test_copied_python_rules_keep_successor_templates` also covers source clear and reload. Copied functions still share the source's live Python globals, so clearing or reloading the source changes the bindings those functions can see.
- **Fixed: abort while destroying a temporary Python Lsystem.** The instrumented baseline entered `Lsystem::~Lsystem` with a pending Python error, called `clear()`, cleared the context dictionary and threw `boost::python::error_already_set` while reinitializing the namespace. The destructor terminated before reaching the turtle reset or `clearBackendState()`. Destruction now releases owned objects without a model reset. A surviving globals dictionary keeps callable state, and the destructor removes its own borrowed `__lsystem__` binding while preserving the pending error. Explicit clear keeps its normal reset path. `test_python_temporary_lsystem_preserves_exception` checks the original parse and runtime errors on an actual temporary. Python-backed objects still require a live interpreter and the GIL during teardown. A separately saved `__lsystem__` reference is borrowed.
- Retained `AxialSequence<ParamModule>` and the existing COW argument layout. Tests exercise empty and nested trees, directional insertion, concatenation, slicing, replacement, copying and moving, stable borrowed views, Python reference identity and release, and rejected conversions. The native adopted-record test checks destruction order and confirms that an extracted field pins the record and model library owner after the original record goes away.
- Remaining boundaries. Python still uses native production-rule compatibility, parallel input checks and argument conversions. Recursive rule sections require the host rule type. The parser compatibility assumptions from session 2 still apply. The session 4 standalone model and performance comparison remain open.

### Session 3 verification

- Rebuilt Release `OFF` and `ON` using the previous CMake caches. `ctest -j6 --test-dir "$D/$mode" --output-on-failure --no-tests=error` passed 9/9 OFF and 11/11 ON. The Python-enabled suite now discovers `lpy_ruleindex` and stages the built package through the embedding runner.
- The staged Release package passed 320 pytest cases across `test_cpp_bindings.py`, `test_model_language.py`, `test_parsing.py` and `test_module_core.py` with 24 warnings. It passed 24 additional cases across `test_axialtree.py`, `test_simple_lsystem.py`, `test_lsystem_as_module.py`, `test_execcontext.py`, `test_execution_context.py` and `test_lsystemiterator.py` with 17 warnings. Logs are `$D/s3-pytest-final.log` and `$D/s3-legacy.log`.
- A separate Release build with `-fsanitize=undefined -fno-sanitize-recover=undefined` passed 11/11 CTest cases and the 10 focused Python cases for rule copying, temporary cleanup and import compatibility. The wider sanitized Python selection stopped on a Boost.Python holder alignment diagnostic while constructing an AxialTree from a list. The instrumented `597ffef` baseline reproduced that diagnostic with `lpy.AxialTree(['A'])`. The unmodified AxialTree regression passes in Release. Logs are `$D/s3-ubsan-crashes.log`, `$D/s3-ubsan-tree.log` and `$D/s3-baseline-ubsan-tree.log`.
- Compile-failure probes against the existing minimal backend produced the intended context, module factory and turtle adapter diagnostics. The installed-core fixture passed 1/1 against the fresh OFF prefix with Python discovery disabled. Its link list contains no Python runtime or C++ backend. The dependency environment still has Python installed.
- The baseline macOS crash report located the null access in `ParametricProduction::generate`. Separate runs against the saved reference exited 139 after source destruction and 0 for self-import. The instrumented `597ffef` temporary reproduced SIGABRT with a pending error during namespace initialization. Reproducers and logs are under `$D/s3-rule-*` and `$D/s3-temp*`.

- Final review on 2026-12-13 confirmed both Release builds were up to date and reran CTest (9/9 OFF, 11/11 ON), the installed-core consumer (1/1) and the three compile-failure probes. The focused Release pytest selection for parsing, loading, tree and context behavior, copied rules and temporary destruction passed 84 cases (260 deselected, 31 warnings). The UBSan rerun passed 11/11 CTest cases and the same 10 focused Python crash and import cases (272 deselected). Logs for the Release reruns are `$D/s3-commit-ctest.log` and `$D/s3-commit-pytest.log`.
- Built the lifetime changes independently from the backend contract in an isolated Release snapshot. `lpy_ruleindex` and `lpy_native_module` passed (2/2), and the corresponding Python ownership and exception tests passed (8 selected, 274 deselected). See `$D/s3-lifetime-build/Testing/Temporary/LastTest.log` and `$D/s3-lifetime-pytest.log`.

### Session 4 decisions and changes

- Started at `ea9dcc8efa7ccc4b679ee7163a4cced39b05167f` on `multilanguage`. `git diff --exit-code ea9dcc8 -- src/cpp/core/` was empty at the start and end, with no untracked core paths. The checkpoint core tree is `47735c5703d5c640a1fef428aca170d4c9a009b6`. Checksums for the two pre-existing untracked paths agree with session 3.
- `test/core/minimal_backend/` registers `minimal` and `.lmin`, masks `!` comments, and lowers integer literals and `[[x]]`, `[[x+n]]`, `[[x*n]]` in successors with one named capture. It uses the shared document, L-string and pattern parsers, `LsystemBuilder`, staged declarations and the existing execution and turtle adapters. The builder requires `Rule::consider(Filter)` even with an empty filter. The fixture implements it using `MatchingRule`'s existing filter storage. All required extension points linked and ran against the checkpoint's installed core. The `%language` header goes before host-specific comments because the pre-dispatch scanner still uses the shared header convention.
- `parameters.lmin` selects the backend by suffix. `parameters.lcpp` selects it by `%language: minimal` despite `.lcpp` being registered as unavailable. Both print `A(1) -> B(2) -> A(4) -> B(5)` and `F(5) ?P(0,0,0) -> F(5) ?P(0,0,5) (1 shape)`. `?P` is the canonical name for `GetPos`. `malformed.lcpp` reports `line 8: expected an integer in minimal expression` in both registry loading and `read`. Invalid input via `setCode` reports `line 4: Invalid symbol '$' in AxialTree.` under the current model's filename. The filename, declarations and derivation survive both failed reloads.

### Session 4 verification

- Reused the Release `OFF` and `ON` caches from session 1. For each `mode`, ran `cmake --build "$D/$mode" -j6` and `ctest -j6 --test-dir "$D/$mode" --output-on-failure --no-tests=error`. The final review checked `lpy_minimal_backend` with `--target lpy_minimal_backend` and reran both CTest suites. OFF passed 9/9 and ON passed 11/11, with zero disabled, skipped or failed tests. The ON build also ran embedding and `ruleindex`.
- Staged the ON kernel with `stage_python_package`. The following selection passed 384 tests with 50 warnings and zero skipped. It includes the historical `test/lpytest/` models, equivalent native and Python turtle output on the branching model, and mixed production and interpretation coverage.

```sh
S=$(mktemp -d)
PYTHONPATH=test python - "$D/ON" "$S/python-current" <<'PY'
from pathlib import Path
import sys
from cembedding.test_cembedding import stage_python_package

build, staging = map(Path, sys.argv[1:])
stage_python_package(build / 'src/wrapper/__lpy_kernel__.so', staging, build / 'src/cpp')
PY
PYTHONPATH="$S/python-current" python -m pytest -q -rs \
  test/test_model_language.py test/test_cpp_bindings.py test/test_backend_contract.py \
  test/test_native_interpretation_hooks.py test/test_lpytest.py test/test_simple_lsystem.py \
  test/test_lsystemiterator.py
```

- Standalone build from the repository root with the session 1 environment and a fresh SDK prefix. At final review, a fresh configure, compile and execution passed CTest 1/1 again. Compiler dependencies, the link line, `otool -L` and dyld traces confirm the consumer uses installed core headers and `liblpy-core` with PlantGL and its dependencies. The dependency prefix itself contains Python. The consumer's compile and runtime dependencies exclude Python, Boost.Python and the C++ backend.

```sh
cmake --install "$D/OFF" --prefix "$S/sdk"
cmake -S test/core/minimal_backend -B "$S/consumer" -G Ninja \
  -DCMAKE_OSX_SYSROOT="$SDKROOT" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$S/sdk;$CONDA_PREFIX" -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE
cmake --build "$S/consumer" --verbose
ctest --test-dir "$S/consumer" -V --no-tests=error
otool -L "$S/consumer/lpy_minimal_backend"
DYLD_PRINT_LIBRARIES=1 "$S/consumer/lpy_minimal_backend" "$PWD/test/core/minimal_backend"
```

### Session 4 benchmarks

- Repeated both session 1 commands three times with the staged `ea9dcc8` build and the saved `bcb40aa` Release build, reversing the build order on the second pass. Both builds use Apple Clang 21, C++17 and `-O2 -DNDEBUG`. Generated C++ models use the default compiler flags without an optimization level. Each process measures seven batches per phase, with three native load samples. All derived and interpreted fingerprints agree with the session 1 records and across Python and C++ for each model and iteration count.
- Run the following from the repository root. `$D/ref` and `$D/python-ref` are the saved build and staged package for `bcb40aa`. To recreate them, configure a `bcb40aa` source archive using the session 1 ON options and stage it with the same procedure above. Set `bench_env` to each build's staging directory in alternating order and give each repetition a distinct `run`. The first two commands using `run.py` repeat session 1. The last measures the focused C++ Koch follow-up.

```sh
ln -s "$D/ON" "$S/build-current"
mkdir "$S/reference"
ln -s "$D/ref" "$S/reference/build-current"
ln -s "$D/python-ref" "$S/reference/python-current"
bench_env="$S"  # Use "$S/reference" for bcb40aa.
run=1
python benchmarks/backend-performance/run.py --envdir "$bench_env" --current-only \
  --model benchmarks/backend-performance/models/ex_lsystem5-40.lpy \
  --model share/examples/ex_vonkoch.lpy --output "$bench_env/default-$run.json"
python benchmarks/backend-performance/run.py --envdir "$bench_env" --current-only \
  --model share/examples/ex_vonkoch.lpy --iterations 7 --output "$bench_env/koch-$run.json"
python benchmarks/backend-performance/run.py --envdir "$bench_env" --cpp-only \
  --model share/examples/ex_vonkoch.lpy --iterations 7 --output "$bench_env/koch-cpp-$run.json"
```

- Values below are in ms. Each cell gives the median of the three process medians and their range. The original measurements for the two main cases are in the baseline table above. The original one-step Koch load, derive and interpret medians were 0.419, 0.00319 and 0.00481 ms in Python and 738.9, 0.00419 and 0.00606 ms in C++. One one-step C++ load sample took 3.59 s. The median for that process was 725.6 ms.

| Model | Iterations | Backend | Load | Derive | Interpret |
| --- | ---: | --- | ---: | ---: | ---: |
| ex_lsystem5-40 | 3 | Python | 0.523 [0.403–0.623] | 0.104 [0.100–0.107] | 0.170 [0.162–0.185] |
| ex_lsystem5-40 | 3 | C++ | 622.5 [611.8–725.3] | 0.172 [0.166–0.238] | 0.184 [0.173–0.191] |
| ex_vonkoch | 1 | Python | 0.380 [0.361–0.399] | 0.00299 [0.00281–0.00319] | 0.00434 [0.00422–0.00456] |
| ex_vonkoch | 1 | C++ | 663.4 [595.4–725.6] | 0.00271 [0.00261–0.00284] | 0.00493 [0.00481–0.00514] |
| ex_vonkoch | 7 | Python | 0.313 [0.288–0.424] | 5.926 [5.492–6.310] | 13.882 [13.664–14.106] |
| ex_vonkoch | 7 | C++ | 654.7 [490.4–666.0] | 11.005 [10.331–11.080] | 14.633 [13.949–14.650] |

- The reference timed backend constructors, including model compilation for C++. Matching, parameter extraction and tree creation contribute to the measured derivation. Session 1 has no separate baselines for parser, registry, matching, extraction, tree construction, mixed rule execution or scene rendering. Mixed rules and scene rendering were exercised by tests.
- The Python harness measured slower C++ interpretation for seven-step Koch in all seven paired runs against `bcb40aa`, including four focused repeats with alternating order. The median paired increase was 4.24% (range 0.30–11.69%). Fingerprints still matched. A direct C++ probe on the same model with 20 timed calls per process and three rotated runs measured 10.929 ms at `bcb40aa`, 10.791 ms at `597ffef` and 10.700 ms at `ea9dcc8` (medians of process medians). The slowdown reproduced in the Python harness. The direct probe did not reproduce it, and the measurements do not identify a cause. The session 4 changes are confined to the fixture and this log.
- Session 4 logs, the repeat script and the raw measurements are under `/private/tmp/lpy-s4.pOvflb`. The final standalone rebuild and dependency audit are under `/private/tmp/lpy-s4-final.mOE9ic`. The final review reused the pytest and benchmark results after confirming that the engine, bindings, Python package and benchmark harness still match the tested inputs.

### Session 5 review

Reviewed `git diff bcb40aa 63866a3` on `multilanguage` (43 files). The session started at `63866a3` with no tracked edits. The untracked parameter-handle benchmark and French report were left alone. No core, native backend, wrapper or benchmark changes in this session. The core tree remains `47735c5703d5c640a1fef428aca170d4c9a009b6`.

| Confirmed defect at 63866a3 | Impact and reproducer | Correction and regression |
| --- | --- | --- |
| `src/cpp/python/lsystem.cpp`, `__importPyFunctions` (194) | Keep `emit = source.context()["emit"]` from a model defining `def emit(x):` with `nproduce F(x)`. Destroy, clear or reload the source, compile `A(x) --> G(x)`, then call the saved helper from a rule on `A(4)`. A recycled production ID silently emitted `G(4)` instead of `F(4)`. A vacant slot instead triggers the existing missing-production check. | Rules already owned their templates. Model functions directly referencing `pproduce` now share a capsule retaining the compilation's templates. Preserve the owner when passing an old helper back as a reload parameter. See `test/test_cpp_bindings.py::test_python_helper_keeps_its_production_template` (four cases). |
| `test/core/minimal_backend/main.cpp`, `SourceBuilder::lower(HostCodeNode)` (316) | `! comment\n\nBAD\n` reported the start of a merged host fragment, line 1, instead of line 3. | `requireTrivia` counts lines and rejects the first unsupported statement. |
| Same file, `SourceBuilder::prepareRule` (327) | Indent `BAD` on the next line after a valid arrow successor. The rule extent included the extra line but lowering silently discarded it. | Check the tail after the operand, allowing comments and whitespace. `checkModelLoading` verifies lines 3 and 6, including a multiline operand, and the previous model after failure. |

### Session 5 validation

- Release on macOS arm64, session 1 environment. Rebuilt with `cmake --build "$D/$mode" -j6` and ran `ctest -j6 --test-dir "$D/$mode" --output-on-failure --no-tests=error`. OFF 9/9, ON 11/11, no disabled or skipped tests. Staged the ON kernel as in session 4. Temporary commands, reproductions, logs and samples are in `/private/tmp/lpy-s5.oaddof`.
- Release pytest passed 425 cases with 80 warnings, no skips. This includes historical models, mixed rules, reload diagnostics, ownership and native/Python parity. The final focused run passed 37 (272 deselected). Reproduce the wider selection in zsh with the staged package on `PYTHONPATH` using `python -m pytest -q -rs test/test_{model_language,cpp_bindings,backend_contract,native_interpretation_hooks,lpytest,simple_lsystem,lsystemiterator,parsing,module_core,axialtree,lsystem_as_module,execcontext,execution_context}.py`.
- The [tutorial](doc/user/minimal_backend.rst) contains the executed CMake commands. Reused the OFF cache, installed into a fresh SDK and built the standalone consumer from scratch. CTest 1/1 and direct execution reproduced both session 4 trees, one shape and both expected errors. The installed target exposes PlantGL. Ninja dependencies (OFF and consumer), the link line, `otool -L` and `DYLD_PRINT_LIBRARIES=1` confirm installed core headers and library, no Python or Boost.Python dependency and no native backend in the consumer. Python discovery was disabled for the consumer and CMake reported the switch unused. Package discovery still requires Qt Core and Boost headers. Python was present in the prefix.
- Sphinx 9.1.1 built HTML offline in a temporary source copy with external inventories and notebook execution disabled. 36 warnings elsewhere, none on the tutorial, integration guide or execution contract. `doc/index.rst` links the tutorial and contract. `doc/user/integration.rst` documents suffixes, unavailable hosts and fixture files. `doc/backend-execution-contract.md` clarifies filter and ownership requirements.

Before committing, both Release builds were up to date. CTest passed again (9/9 OFF, 11/11 ON, installed consumer 1/1). A freshly staged ON package passed the same 37 focused tests (272 deselected) and the helper collection probe. The offline Sphinx rebuild again had 36 warnings outside the three backend pages. See `commit-*.log` and `release.py` in the session directory. The wider 425-test run used the same code. Koch statistics were recomputed from the saved samples without rerunning the benchmark.

### Koch at seven iterations

Before edits, repeated the session 4 `--cpp-only` command and the saved direct C++ probe in four pairs, alternating reference/current order. Used the saved `bcb40aa` and session 4 builds with the same model and unchanged engine at `63866a3`. Medians of process medians in ms, with the median and range of within-pair changes:

| Path | Reference | Current | Paired change |
| --- | ---: | ---: | ---: |
| Python harness, C++ backend | 13.309 | 13.362 | +0.41% [−0.21%, +0.62%] |
| Direct C++ | 11.470 | 11.677 | +0.32% [−2.56%, +7.27%] |

The earlier seven harness pairs showed +4.24% while the direct probe did not. The new pairs did not reproduce a consistent 4% shift. All harness fingerprints matched (32,769 modules). The wrapper in `src/wrapper/cpp/export_lsystem.cpp` extracts an AxialTree reference and returns the interpreted tree to Python. `run.py` times seven single calls here, collecting garbage before each timed batch. The direct probe checks equality, then measures consecutive C++ calls including result destruction, discarding the first of 21. These protocols do not isolate wrapper cost or identify a cause. No performance changes. See `bench.sh` and `stats.py` in the session directory.

### Limits and local commits

- The evidence covers the tested models and platforms only. A host without Python installed, Windows, Linux, the full Python suite, binary compatibility and a new sanitizer run remain unverified. Rebuild consumers after the parser option and Python class layout changes. The session 3 Boost.Python alignment issue remains open. Preserve the legacy parser defaults and header scanner limitations described above.
- The Python fix covers Python functions visible in model globals at compilation with a direct `pproduce` reference. Arbitrary nested or decorated callables and Cython were not validated. A retained function can keep the compilation's whole template list until garbage collection. A separate probe confirmed that collecting the last helper released its production ID. Shared globals still change on explicit clear or reload. Python teardown requires the GIL and a live interpreter.
- Session 5 commits in order
  1. `b0dd71d` Keep production templates alive for saved Python model helpers
  2. `63c2d5d` Reject trailing minimal backend code and report the offending line
  3. Document and verify the L-Py backend extension workflow (this report and the documentation)

## Local integration with master

The integration starts at `fredboudon/lpy` master `a0f6b49` and merges
`multilanguage` at `a128a72` (common ancestor `8046398`). The session 5
results above describe the branch before this merge.

- The shared parser uses the grammar tables from PR #51. Backend-specific
  compilation, Python tracebacks and namespace ownership stay outside the
  core. A successful Python reload now preserves previous context handles
  and their globals. Explicit clear still changes the live namespace.
- The pre-merge Python backend crashed on the pasted-source syntax test.
  The merged implementation tracks original lines across inclusions and
  keeps the previous model after a failed reload. The additional EOF test
  covers both paste directives without a terminating newline.
- Two integration failures exposed an ambiguous comma in
  `InLeftContext(,A(left), captures)`. The shared parser now scans the
  host expression from the right, preserving the comma module on the left.
- Release builds on macOS arm64 passed CTest with Python (11/11) and
  without (9/9). The standalone embedding build passed 2/2. The external
  minimal backend passed 1/1 against the installed Python-free SDK, including
  diagnostics on lines 8 and 4. Python was installed on the host.
- `python test/check_lpy_grammars.py` verified five tables, 1,071 headers
  and 170 declarations across 318 files. Running
  `python test/compare_lpy_example_tokens.py --jobs 6` yielded traces
  for 181 of 182 examples and no mismatches. All nine load failures reproduced
  with the pre-merge kernel. Four require missing modules, three use Python 2
  constructs, one uses Cython and one explicitly requests C++. The latter produced
  `Result(42)` with `LsystemCpp`.
- Separate pytest runs passed 134 targeted cases, the 425 session 5
  regressions including native models, 61 matching cases and 41 additional
  model and runtime cases. These runs did not cover the full GUI suite,
  other platforms, sanitizers or performance benchmarks.
