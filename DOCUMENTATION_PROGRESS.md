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

## Validation recorded in Session 0 (historical)

| Check | Result |
| --- | --- |
| Branch and base | `git status --short --branch` confirmed the branch switch. `git rev-parse HEAD master` returned matching commits. |
| Grammar and repository fixtures | The system Python lacked `lark`. Retried using the existing `plantgl-devel` Conda interpreter with `PYTHONDONTWRITEBYTECODE=1`. All five generated C++ tables verified, with 1,071 rule headers and 170 module declarations accepted across 318 tracked LPy files scanned. |
| Documentation build and API generation | Pending. `sphinx-build`, Doxygen and Graphviz `dot` were not found on the active PATH. No HTML, generated API or diagrams were built during the audit. |
| Runtime and SDK tests | Pending for the documentation work. The [local integration record](MULTILANGUAGE_PROGRESS.md#local-integration-with-master) reports macOS arm64 CTest results of 11/11 for the Python-enabled configuration, 9/9 for the native configuration, 2/2 for standalone embedding and 1/1 for the external minimal backend. These are historical results. Session 0 did not run CTest, the runtime pytest suite or a Studio smoke test. |

## Build and validation commands

Run from the repository root. The following recipes cover both local checks and the broader CI workflow. See the implementation record below for the checks actually run.

### Sphinx

The active inputs are [doc/conf.py](doc/conf.py), [doc/environment.yml](doc/environment.yml) and [Read the Docs configuration](.readthedocs.yaml). Build with an importable L-Py and working distribution metadata. Compare package/kernel provenance before trusting autodoc. The RTD environment currently pulls a packaged distribution. HTML and doctests no longer fetch a remote Python inventory. The external link checker requires network access.

```sh
python -c 'from importlib.metadata import version; import openalea.lpy as lpy; import openalea.lpy.__lpy_kernel__ as kernel; print(version("openalea.lpy"), lpy.__file__, kernel.__file__)'
DOC_OUT="$(mktemp -d)"
sphinx-build -b html -w "$DOC_OUT/html-warnings.log" doc "$DOC_OUT/html"
sphinx-build -E -a -n -W --keep-going -t local_api -b html doc "$DOC_OUT/html-strict"
python doc/check_site.py "$DOC_OUT/html-strict"
sphinx-build -b doctest doc "$DOC_OUT/doctest"
sphinx-build -b linkcheck doc "$DOC_OUT/linkcheck"
```

Record the first HTML warnings before enabling the strict gate for migration checks. Use the doctest builder for marked examples and run the standalone models via their own entry points. Sphinx invokes Doxygen and Graphviz directly. See the [build guide](doc/developer/documentation.rst).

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
| 2 | Getting started and model syntax | Complete |
| 3 | Rules, contexts and matching | Complete |
| 4 | Lifecycle, options and turtle | Complete |
| 5 | Studio and Python workflows | Complete |
| 6 | Native models and C++ embedding | Complete |
| 7 | Component architecture and data lifetimes | Complete |
| 8 | Parsing, loading and engine algorithms | Complete |
| 9 | Extension contract and standalone tutorial | Complete |
| 10 | Python reference | Complete |
| 11 | C++ reference | Complete |
| 12 | Integration and publication checks | Complete |

## Implementation checks

The documentation branch starts at `3b95ea7`. All work was local.
The engine, public interfaces, test fixtures and master branch are unchanged.
The documentation download `doc/_downloads/tropism.lpy` was corrected.
All results below refer to macOS arm64 with the plantgl-devel environment.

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

### Sessions 2–6 · Modelling and applications

- The User Guide now progresses from installation and a first derivation
  through grammar, matching, lifecycle, turtle commands, Studio, Python
  scripting and native embedding. The former integration URL routes readers
  to task pages. The help card was checked against registration, and the
  incorrect top diameter wording for line commands was corrected to radius.
- Five grammar tables matched, with 1,071 headers and 170 declarations
  accepted across 318 files. Token replay covered `ex_lsystem1.lpy` through
  `ex_lsystem3.lpy` and all five architectural tutorial models. Eight models
  loaded, producing 102 production strings, 60 patterns and 94 constructs
  with no mismatches.
- All 24 turtle downloads rendered headlessly after substituting numeric
  arguments for the NumPy integer vector in the tropism example. Checked
  discrete and continuous tropism on both backends, the Massart model,
  two concave polygons and the combined shape. The Python driver for
  `share/examples/lcpp/branching.lcpp` produced 63 shapes in five steps.
- Studio opened a temporary model in a real Qt window. The simulation
  produced `F(2)`, changing a context parameter produced `F(4)`, and
  triggering the debugger reloaded and derived `F(2)`. The graphical scalar
  round trip also passed. This was an automated smoke test, without a
  manual walkthrough of every menu. Obsolete Studio screenshots were
  removed. The offscreen Qt plugin failed to create OpenGL contexts and
  crashed during debugging. A probe with the console disabled encountered
  a missing shell attribute. The standard Qt window with its console
  succeeded. No Studio code was changed.

### Sessions 7–9 · Internals and extensions

- Six SVG diagrams cover dependencies, classes and ownership, model
  loading, a derivation step and rendering. Inline DOT also expresses
  sequence and failure paths without a second diagram toolchain.
- The focused regression run passed 456 tests with 90 warnings. It used
  `python -m pytest -q --tb=short` on the following test files, with the
  staged kernel first on `PYTHONPATH`.

```sh
python -m pytest -q --tb=short test/test_{model_language,grammar_compatibility,module_declarations,rule_bodies,matching,backward_context,rule_headers,tree_matching,cpp_bindings,backend_contract,execution_context,native_interpretation_hooks,genscene,interpret,debugger,lsystemiterator,module_core,pasted_source_locations,setcode_transaction,axialtree}.py
```

- The default command-line tools selected a macOS SDK whose text-based
  library stubs the available linker could not read. This caused 125
  failures in the first pytest run and native CTest failures. Repeating
  with the Xcode SDK in `SDKROOT` and `CMAKE_OSX_SYSROOT` resolved them.
  The Python-enabled build from the integration was reused for CTest
  (11/11). A clean native Release build passed 9/9 with Python disabled.
- Installed the native SDK in a temporary prefix. The embedding example
  built both from source and from the installed examples and returned
  `Result(42)`. The separate minimal consumer linked `LPy::core` with
  Python discovery disabled. Both suffix and header dispatch produced
  `B(5)`, one shape and `?P(0,0,5)`. Diagnostics on lines 8 and 4 and
  failed-reload assertions passed. Rebuilt and passed CTest again using
  the five downloads from the generated site in a new source directory.

### Sessions 10–12 · Reference and publication

- Sphinx 8.2.3, Graphviz 14.1.2, Doxygen 1.18.0 and Breathe 5.1.0 were
  installed in temporary directories. The scoped Doxygen XML includes
  `core::AxialTree`, `cpp::Lsystem` and `model::DerivationEvent`. Their
  selected methods appear in the rendered pages. Only namespace prefixes
  lacking C++ domain targets are exempted from Sphinx's identifier check.
- Curated Python-domain declarations keep Boost.Python overloads readable.
  Local autodoc illustrates iterator behavior. The inherited-member sweep
  generated enum warnings, and viewcode produced links to unavailable
  binary sources. Both were removed. The site check verifies Python names,
  not every overload or binary compatibility.
- Fresh HTML builds with and without `-t local_api` passed `-E -a -n -W
  --keep-going` with no warnings. In each build, `doc/check_site.py`
  verified 42 HTML files, 40 downloads and 74 distinct Python exports
  with no broken internal links. All 49 original explicit reST labels
  remain. All 74 doctests passed. Six SVG files parsed as XML.
- A clean strict HTML build from a Git archive of the tracked inputs also
  passed, including the rendered site check. An ignored HTML preview is
  available locally in `doc/_build/documentation-f7fafa8/`.
- External linkcheck on the migration draft returned 56 working URLs, one
  DOI redirect and one DNS failure for the legacy L-studio host. The
  attribution now remains as text. Five tutorial links became downloads.
  After GitHub throttling subsided, all 51 pinned source and test links
  passed online and independently with `git cat-file` against `3b95ea7`.
  The final source URL inventory matches the checked links and redirect,
  apart from the repository clone command.
- Linux, Windows, hosted Read the Docs, a fresh Conda environment solve
  and every Studio control remain unverified. The published references
  intentionally select entry points rather than every internal symbol.

### Local commits

| Commit | Scope |
| --- | --- |
| `f49a460` | Planning, Sphinx baseline and guide navigation |
| `645024c` | Architecture, ownership, loading and execution |
| `e1efe40` | Extension contract and standalone tutorial |
| `0b84454` | Turtle, tropism and command reference |
| `3be5878` | User workflows and migration of backend adapters |
| `f7fafa8` | Python and C++ reference, build instructions and site checks |

The final documentation-only commit records these checks. No push or merge
was performed.
