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
| 3 | Pending | Include the pre-existing ruleindex crash below |
| 4 | Pending | Standalone fixture and repeat measurements |
| 5 | Pending | Review and documentation |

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
- **Separate baseline failure**. The previously undiscovered `test/core/ruleindex.cpp` segfaults in ParametricProduction::generate during copy_python_subsystem on both the original SHA (git archive) and this build. Reproduce by adding an executable for ruleindex.cpp linked to `lpy Python3::Python` with `-UNDEBUG`, then run with the staged package on PYTHONPATH. Left outside CTest pending session 3. See `$D/orig.sh` and `$D/ref.log`.

### Session 2
- Reused the Release builds and staging procedure above. Before extraction, native parsing passed and both new host output tests passed. After extraction, CTest OFF 9/9 and ON 10/10 passed, none disabled or skipped. The third syntax fixture also passed as a separate C++17 executable linked only to `lpy-core` plus system libraries.
- The following selection passed on both the updated build and the saved `bcb40aa` reference (parser files identical to `fbdbe81`). Each run had 100 passed, 213 deselected, 21 warnings. Logs in `$D/s2e.log`, `$D/s2pytest.log`, `$D/s2ref-final.log`. Full Python suite untested.

```sh
PYTHONPATH="$D/python-current" python -m pytest -q test/test_parsing.py test/test_model_language.py test/test_module_core.py test/test_cpp_bindings.py -k 'test_parsing or test_model_language or test_module_core or host_boundaries or unterminated_python or parsing_from_code or indented_rules or multiline or nproduce or makestring or context_quer or module_declarations or module_metadata or nested_alternatives or pattern_argument or filters_follow or group_directive or rule_groups or numeric_directives'
```

- Fixed two regressions during extraction. The C++ module declaration test caught trailing hash comments. Raw Python module attributes now retain the original unterminated-string error on the declaration line. On both reference and updated builds, calling `lpy.Lsystem().setCode(...)` on a temporary with an unterminated attribute can abort in the destructor during exception propagation. The diagnostic test holds a named system alive. Investigate lifetime separately in session 3.

- Review on 2026-12-13 restored the five-argument `parseModuleDeclarations` overload and quoted attributes for legacy braced callers with raw input. The original build passed the expanded C++ characterization and four Python cases. The final Release builds passed CTest OFF 9/9 and ON 10/10 and the same 100 pytest cases (213 deselected, 21 warnings). The strengthened fixture treats `def` as a rule name and `#` as a module. It passed in both rebuilt parsing executables and independently with only `lpy-core` and system libraries. Logs in `$D/s2check.log`, `$D/review2.log` and `$D/s2pytest.log`.

## Resume here
- Stop at the session 2 checkpoint. On request, start session 3 with the CRTP execution contract and ownership tests. Include both baseline lifetime failures above.
