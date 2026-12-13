.. _lpy_developer_parsing_loading:

Parsing and model loading
=========================

Backend selection and source ownership
--------------------------------------

The package's ``load_model`` uses a ``ModelLoaderRegistry`` whose
entries pair a backend identifier with a loader and recognized suffixes.
The registry reads the file and checks for a leading ``%language:``
declaration before looking up the suffix. It blanks the directive text
to preserve line positions and passes the source and filename to the
selected loader. In a concrete system, ``read`` and ``setCode``
work with that system's backend. An explicit header naming a different
backend raises a mismatch. Reading a file and reloading an existing
system take the execution guard through the shared entry points.

Both backends parse into a ``SourceDocument`` that owns the input
string, a layout string, and a ``SyntaxTree``. The layout scanner masks
host strings and comments so the shared parser can find L-Py syntax.
``HostPolicy`` supplies the host-specific boundaries for directives,
rules, module strings, and embedded code. The AST records shared
constructs such as module declarations, groups, rule headers, and
production commands alongside spans of host code. A ``SourceSpan``
contains half-open byte offsets and a one-based line number. Its
``text()`` view borrows the source, and the staged
``LsystemBuildPlan`` borrows AST nodes until model assembly completes.
Backend lowering evaluates host expressions and turns the structural
patterns into executable rules.

See the `loader registry`_, `Python loader registration`_, `language
directive scanner`_, `source document`_, and `AST parser`_. The `model
language tests`_ cover dispatch, and the `core parsing tests`_ cover
shared syntax and host boundaries.

Load and reload sequence
------------------------

.. graphviz::
   :caption: Load and reload through the two built-in backends. Dashed arrows show failure paths.
   :alt: Python checkpoints the working model, expands and parses source, and runs generated Python to build it. Failure restores the checkpoint and previous context. C++ parses and builds a candidate model before publishing it. Failure before publication discards the candidate.

   digraph load {
     graph [bgcolor="white", rankdir=TB, nodesep=0.25, ranksep=0.38];
     node [shape=box, style=rounded, fontname="Helvetica", fontsize=11, margin="0.11,0.07"];
     read [label="Validate source and backend"];
     py [label="Python\nCheckpoint working model"];
     pysrc [label="Expand includes, initialize,\nparse source, lower AST"];
     pybuild [label="Execute generated Python\nand finish model"];
     pyok [label="Keep loaded model"];
     pyfail [label="Restore checkpoint\nand previous context"];
     c [label="C++\nParse source and lower AST"];
     ccompile [label="Compile and load\ntemporary model library"];
     cbuild [label="Assemble and validate\nstaged model"];
     cok [label="Publish backend resources\nand swap derivation state"];
     cfail [label="Discard candidate"];
     read -> py -> pysrc -> pybuild -> pyok;
     read -> c -> ccompile -> cbuild -> cok;
     {pysrc pybuild} -> pyfail [style=dashed];
     {c ccompile cbuild} -> cfail [style=dashed];
     {rank=same; py; c;}
     {rank=same; pysrc; ccompile;}
     {rank=same; pybuild; cbuild;}
     {rank=same; pyok; cok;}
   }

Python working model
~~~~~~~~~~~~~~~~~~~~

The Python loader expands ``%pastefile`` and ``%pastemodule`` and
records the original filename and line of each expanded line.
Initialization configures the context before parsing the rest of the
model, so matching options can affect the syntax accepted by the
parser. The builder visits nodes in source order. The backend generates
Python source, compiles and executes it in the model namespace, and
imports the generated functions. It then reads the axiom, applies
numeric settings, and finalizes lifecycle hooks and any configured axiom
decomposition. The location map remaps exceptions from loading and from
rule execution to the original parent or included file.

``reloadWorkingModel`` checkpoints declaration bindings and
execution settings, moves the previous derivation state aside, and
preserves the cached scene. Python separately saves namespace
bindings, production templates, and turtle settings. On failure it
restores these, preserving the original Python exception while
unwinding. The namespace snapshots copy the dictionaries and retain
the original objects. Side effects performed by host code on those
objects or outside the model remain outside that rollback.

When reloading a previously compiled model with a system binding, Python
uses a fresh context. Success installs it and transfers current status
if the old context was current. Existing handles to the previous context
remain valid. Failure restores the old context pointer and its system
binding.

See the `Python source builder`_, `Python reload implementation`_,
`pasted-source location tests`_, and `setCode transaction tests`_.

C++ staged model
~~~~~~~~~~~~~~~~

The C++ loader lowers the AST and compiles a shared library in a
temporary directory. The lowerer records the source nodes needed by
each build phase. The builder binds declarations and filters in source
order, builds context query patterns, obtains the axiom, then applies
numeric settings, groups, and rules. The builder resolves rule IDs
within each rule section and group. The compiler source generator emits
``#line`` directives for model code, and the native loader adds the
model's filename to error messages.

``reloadPreparedModel`` builds into a temporary core system and
validates rule compatibility before invoking the publication callback.
The callback prepares the factory and hook functions, installs staged
declarations and hooks in the native context, and stores the factory.
The core then swaps derivation state, advances the rule revision, and
clears the scene cache. Parse, compile, or build failures before
publication leave the old derivation and context in place. Rules,
records, or callbacks that still retain the previous library can keep it
loaded after a successful reload. See :doc:`data-and-lifetimes`.

See the `shared assembly order`_, `native builder and publication`_,
`native source generator`_, and `cross-backend reload tests`_. The
tests cover malformed models, failed initialization and compilation,
and preservation of filename, axiom, and scene. The `execution context
tests`_ cover restoration of Python matching and execution state.

.. _loader registry: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/model_loader.h
.. _Python loader registration: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/wrapper/lsystems_wrapper.cpp
.. _language directive scanner: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/parsing/model_language.cpp
.. _source document: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/parsing/syntax_tree.h
.. _AST parser: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/parsing/syntax_tree.cpp
.. _model language tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_model_language.py
.. _core parsing tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/core/parsing.cpp
.. _Python source builder: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/python/source_builder.cpp
.. _Python reload implementation: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/python/lsystem.cpp
.. _pasted-source location tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_pasted_source_locations.py
.. _setCode transaction tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_setcode_transaction.py
.. _shared assembly order: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/lsystembuilder.h
.. _native builder and publication: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/cpp/source_builder.cpp
.. _native source generator: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/cpp/codegen/source_generator.cpp
.. _cross-backend reload tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_cpp_bindings.py
.. _execution context tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_execution_context.py
