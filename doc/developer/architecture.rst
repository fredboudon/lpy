.. _lpy_developer_architecture:

Component architecture
======================

L-Py has a shared C++ engine and two built-in language backends. Both
backends use the same axial tree, rule selection, and turtle command routing.
Each backend supplies host code compilation, argument storage and matching
policy, and context services. Studio runs the Python-hosted system through
the Python package. The package can also wrap a native C++ system.

Build targets
-------------

.. graphviz::
   :caption: Build dependencies. Arrows point from each consumer to a direct dependency.
   :alt: The Python extension links the Python and C++ backends. Both backends link the core, and the Python backend also links the C++ backend. The core links PlantGL and Threads. The backends link Qt Core. The native backend uses Boost headers and the extension and Python backend use Python and Boost.Python.

   digraph targets {
     graph [bgcolor="white", rankdir=TB, nodesep=0.25, ranksep=0.4];
     node [shape=box, style=rounded, fontname="Helvetica", fontsize=11, margin="0.11,0.07"];
     edge [fontname="Helvetica", fontsize=10];
     wrapper [label="__lpy_kernel__"];
     py [label="lpy-python\n(optional)"];
     native [label="lpy-cpp\nLPy::cpp"];
     core [label="lpy-core\nLPy::core"];
     pydeps [label="Python / Boost.Python"];
     pg [label="PlantGL"];
     qt [label="Qt Core"];
     boost [label="Boost headers"];
     threads [label="Threads"];
     wrapper -> {py native pydeps};
     py -> {native core pydeps qt};
     native -> {core qt boost};
     core -> {pg threads};
     {rank=same; pydeps; py;}
     {rank=same; native; qt; boost;}
   }

The installed CMake package exports ``LPy::core`` and ``LPy::cpp``.
The core publicly links PlantGL and uses Threads privately. The native
runtime publicly links the core and Boost headers and privately uses Qt
Core and the platform's dynamic loader libraries where required.
``LPY_BUILD_PYTHON`` controls the Python backend and extension. The Python
backend links the native runtime so it can process native production rules
and native argument layouts in a Python-hosted system.

There is also a runtime compilation path. The native backend lowers
``.lcpp`` source to C++, invokes the runtime compiler with the installed or
build-tree ``lpy/model`` headers, and loads the resulting shared library.
Model headers expose the vocabulary used inside a model, such as
``lpy::model::Module`` and ``lpy::model::DerivationEvent``. An embedding
application uses the SDK's ``lpy::cpp::Lsystem`` to load and run the model.
The minimal backend fixture exercises a third path by linking only
``LPy::core`` and defining its own model policy.

See the `engine targets`_, `extension target`_, `installed CMake package`_,
`runtime compiler`_, and `minimal backend consumer`_.

Systems, rules, and contexts
----------------------------

.. graphviz::
   :caption: Public inheritance within each class family. Arrows point from derived classes to their bases.
   :alt: RuleExecution extends the core Lsystem. SystemExecution extends RuleExecution and the frame and interpretation mixins. Backend systems specialize SystemExecution. MatchingRule extends the core rule and has Python and native specializations. Both backend contexts extend LsysContextWithProduction.

   digraph classes {
     graph [bgcolor="white", rankdir=BT, nodesep=0.20, ranksep=0.40];
     node [shape=box, style=rounded, fontname="Helvetica", fontsize=10, margin="0.08,0.05"];
     edge [arrowhead=empty];
     subgraph cluster_systems {
       label="Systems"; fontname="Helvetica"; color="#a6a6a6";
       s [label="core::Lsystem"];
       re [label="RuleExecution<Rule>"];
       se [label="SystemExecution\n<Backend, Rule, Args>"];
       frame [label="FrameExecution\n<Backend>"];
       interp [label="InterpretationExecution\n<Backend>"];
       bs [label="python::Lsystem\ncpp::Lsystem"];
       bs -> se; se -> {re frame interp}; re -> s;
     }
     subgraph cluster_rules {
       label="Rules"; fontname="Helvetica"; color="#a6a6a6";
       r [label="core::LsysRule"];
       mr [label="MatchingRule\n<RuleBackend>"];
       br [label="python::LsysRule\ncpp::LsysRule"];
       br -> mr; mr -> r;
     }
     subgraph cluster_contexts {
       label="Contexts"; fontname="Helvetica"; color="#a6a6a6";
       c [label="core::LsysContext"];
       cp [label="LsysContextWithProduction"];
       cc [label="cpp::LsysContext"];
       pc [label="python::LsysContext"];
       lc [label="LocalContext\nGlobalContext"];
       lc -> pc; {cc pc} -> cp; cp -> c;
     }
   }

``core::Lsystem`` owns the axiom, rule groups, derivation limits, model
filename, and execution guard. Groups own rule clones through the base
``core::LsysRule`` interface. ``RuleExecution<Rule>`` adds typed
matching and rewriting. ``MatchingRule<RuleBackend>`` uses the backend
policy for patterns and capture representation.

``SystemExecution<Backend, Rule, Args>`` and its frame and interpretation
mixins call backend services through the curiously recurring template pattern
(CRTP). Each concrete backend passes its own type as ``Backend``.
This lets the shared entry points use the concrete context, turtles, and
rendering adapters. Hooks cross a separate boundary through the context's
``invokeHook`` implementation. The context owns module bindings and
execution settings, and ``LsysContextWithProduction`` provides the
production buffer. Python supplies the namespaces and callable hooks.
The native context dispatches hooks backed by compiled functions.

The execution guard uses an atomic flag to reject overlapping or reentrant
guarded operations on one system. Context activation is a separate scope.
``ContextMaintainer`` enters the owning context when necessary and
restores the previous active context when leaving the scope.

See the `system base`_, `typed execution`_, `context declarations`_,
`rule declarations`_, `Python context`_, and `native context`_.
The `backend lifecycle tests`_ and `execution context tests`_ cover
the shared execution path and reentrancy.

Continue with :doc:`data-and-lifetimes`, :doc:`parsing-and-loading`, or
:doc:`execution-and-rendering`. See the :doc:`../backend-execution-contract`
for hooks a backend implements.

.. _engine targets: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/CMakeLists.txt
.. _extension target: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/wrapper/CMakeLists.txt
.. _installed CMake package: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/cmake/LPyConfig.cmake.in
.. _runtime compiler: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/cpp/compiled_model.cpp
.. _minimal backend consumer: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/core/minimal_backend/CMakeLists.txt
.. _system base: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/lsystem.h
.. _typed execution: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/systemexecution.h
.. _context declarations: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/lsyscontext.h
.. _rule declarations: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/lsysrule.h
.. _Python context: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/python/lsyscontext.h
.. _native context: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/cpp/lsyscontext.h
.. _backend lifecycle tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_backend_contract.py
.. _execution context tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_execution_context.py
