# L-Py documentation progress

## Session 0 baseline

- Audited on 2026-12-13 from local `master` at `3b95ea7f191935dd8fde9fe37d63712b36f22652`, the multilanguage merge that preserves the PR #51 parser behavior. Local `master` matched the local `origin/master` tracking ref. No fetch was used.
- Git reported no tracked changes or non-ignored untracked files before the switch. Created and activated `codex/documentation` at the same commit. Existing ignored files and build directories were left in place.
- Reviewed the active Sphinx/RTD configuration, user and backend documentation, public exports and installed targets, relevant declarations, examples and tests. The inventory, migration decisions and checks are in [DOCUMENTATION_ROADMAP.md](DOCUMENTATION_ROADMAP.md).
- Session 0 created these two planning files. No guides, engine, interfaces or build configuration were edited. No dependencies were installed and no commits or pushes were made.

## Decisions

- Organize the published documentation into User Guide, Developer Guide, Extension Guide and API Reference. Keep usable pages, examples, images and labels. Divide the current integration page by task and preserve incoming links.
- Use explicit Common, Python and C++ scope where behavior differs. Describe `LsystemCpp` from Python as access to the native backend and keep the Studio workflow, native model authoring and native embedding distinct.
- Use the existing backend execution contract for normative extension requirements and the standalone CMake consumer for the extension tutorial. Validate against installed `LPy::core` and keep the `LPy::cpp` embedding example in the User Guide.
- Establish a Sphinx baseline first, including package provenance and warnings. Prototype curated autodoc and autosummary for Python and Doxygen XML/Breathe for C++; record fallback coverage for signatures or declarations that need manual pages.

## Validation recorded in Session 0

| Check | Result |
| --- | --- |
| Branch and base | `git status --short --branch` confirmed the branch switch. `git rev-parse HEAD master` returned matching commits. |
| Grammar and repository fixtures | The system Python lacked `lark`. Retried using the existing `plantgl-devel` Conda interpreter with `PYTHONDONTWRITEBYTECODE=1`. All five generated C++ tables verified, with 1,071 rule headers and 170 module declarations accepted across 318 tracked LPy files scanned. |
| Documentation build and API generation | Pending. `sphinx-build`, Doxygen and Graphviz `dot` were not found on the active PATH. No HTML, generated API or diagrams were built during the audit. |
| Runtime and SDK tests | Pending for the documentation work. The [local integration record](MULTILANGUAGE_PROGRESS.md#local-integration-with-master) reports macOS arm64 CTest results of 11/11 for the Python-enabled configuration, 9/9 for the native configuration, 2/2 for standalone embedding and 1/1 for the external minimal backend. These are historical results. Session 0 did not run CTest, the runtime pytest suite or a Studio smoke test. |

## Build and validation commands

Run from the repository root in an environment that already provides the necessary tools for the relevant check. Except for the grammar check and Git status, the commands below were identified for subsequent sessions.

### Sphinx

The active inputs are [doc/conf.py](doc/conf.py), [doc/environment.yml](doc/environment.yml) and [Read the Docs configuration](.readthedocs.yaml). Build with an importable L-Py and working distribution metadata. Compare package/kernel provenance before trusting autodoc. The RTD environment currently pulls a packaged distribution. The Python standard-library inventory in `intersphinx_mapping` and the link checker can require network access.

```sh
python -c 'from importlib.metadata import version; import openalea.lpy as lpy; import openalea.lpy.__lpy_kernel__ as kernel; print(version("openalea.lpy"), lpy.__file__, kernel.__file__)'
DOC_OUT="$(mktemp -d)"
sphinx-build -b html -w "$DOC_OUT/html-warnings.log" doc "$DOC_OUT/html"
sphinx-build -E -a -n -W --keep-going -b html doc "$DOC_OUT/html-strict"
sphinx-build -b doctest doc "$DOC_OUT/doctest"
sphinx-build -b linkcheck doc "$DOC_OUT/linkcheck"
```

Record the first HTML warnings before enabling the strict gate for migration checks. Use the doctest builder for marked examples and run the standalone models via their own entry points. Doxygen/Breathe and diagram commands will be pinned once their session prototypes are verified.

### Grammar and Python-backed checks

```sh
PYTHONDONTWRITEBYTECODE=1 python test/check_lpy_grammars.py
python test/compare_lpy_example_tokens.py --jobs 6
python -m pytest -q test/test_model_language.py test/test_backend_contract.py \
  test/test_execution_context.py test/test_setcode_transaction.py \
  test/test_native_interpretation_hooks.py test/test_cpp_bindings.py
```

The grammar and token scripts use `lark`; the latter also loads models with the installed or staged Python kernel. Use selected model paths for focused checks. Review failures independently of token mismatches. Legacy examples may depend on extra packages or use outdated constructs. Use the stage-and-test CI path below when the installed extension does not match the checkout. Studio checks need a working Qt/PlantGL graphical environment.

### CMake, CTest and installed SDK

The [backend CI entry point](test/run_backend_ci.py) uses the active Conda prefix and Ninja, and is called by [the backend workflow](.github/workflows/backend_ci.yml). With `python` it builds and runs CTest, stages the just-built extension and runs pytest excluding `test/test_ui.py`. With `native` it builds without Python, installs the SDK to a temporary prefix and validates the embedding example and minimal backend.

```sh
LPY_CHECK="$(mktemp -d)"
python test/run_backend_ci.py python --build-dir "$LPY_CHECK/python"
python test/run_backend_ci.py native --build-dir "$LPY_CHECK/native"
```

For direct SDK and external extension validation after the native build above, use a temporary install and clean consumer build. Set `CMAKE_OSX_SYSROOT` at configure time on macOS if required by the toolchain. On Windows use the appropriate compiler shell and dependency prefixes as shown by CI. The current native package resolves PlantGL, Boost headers and Qt Core.

```sh
ctest --test-dir "$LPY_CHECK/native" --output-on-failure --no-tests=error
cmake --install "$LPY_CHECK/native" --prefix "$LPY_CHECK/sdk"
cmake -S test/core/minimal_backend -B "$LPY_CHECK/minimal" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$LPY_CHECK/sdk;$CONDA_PREFIX" \
  -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE
cmake --build "$LPY_CHECK/minimal" --verbose
ctest --test-dir "$LPY_CHECK/minimal" -V --no-tests=error
```

The [minimal backend tutorial](doc/user/minimal_backend.rst) has the full native build and external consumer commands. The [README](README.rst) gives the separate consumer command sequence for `LPy::cpp`; its fixture intentionally exercises C++ model loading even when the file has a `.lpy` suffix.

## Session tracker

| Session | Scope | Status |
| --- | --- | --- |
| 0 | Audit and planning | Complete |
| 1 | Sphinx baseline and navigation | Complete |
| 2 | Getting started and model syntax | Planned |
| 3 | Rules, contexts and matching | Planned |
| 4 | Lifecycle, options and turtle | Planned |
| 5 | Studio and Python workflows | Planned |
| 6 | Native models and C++ embedding | Planned |
| 7 | Component architecture and data lifetimes | Planned |
| 8 | Parsing, loading and engine algorithms | Planned |
| 9 | Extension contract and standalone tutorial | Planned |
| 10 | Python reference | Planned |
| 11 | C++ reference | Planned |
| 12 | Integration and publication checks | Planned |

## Implementation checks

### Session 1

The original HTML build produced 35 warnings with Sphinx 8.2.3. The first
navigation pass produced 29. The baseline included an unavailable Python
inventory, inherited enum docstrings, orphan pages, theme options, title
lengths, block lexers and help-card spacing. The guide indexes were verified
on a copy of the original pages before integrating concurrent edits.

The local package was staged from the merge at
`/private/tmp/lpy-merge.xEF3mH/python/openalea/lpy` with kernel
`__lpy_kernel__.so` in the same directory. Installed distribution metadata
reported 3.15.1. The published version now comes from the checkout.
The historical context report is excluded from publication. Building with
Make no longer regenerates the help card over a reviewed file.
