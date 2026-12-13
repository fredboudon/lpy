.. _lpy_developer_execution_rendering:

Execution and rendering
=======================

Derivation
----------

.. graphviz::
   :caption: A typed derivation run and the work of one iteration.
   :alt: Derive activates the context and calls Start for step zero. An iteration handles selection, calls StartEach, selects candidates and runs any needed turtle query pass, rewrites and decomposes the tree, and calls EndEach. End runs at the configured derivation length.

   digraph derivation {
     graph [bgcolor="white", rankdir=TB, nodesep=0.25, ranksep=0.36];
     node [shape=box, style=rounded, fontname="Helvetica", fontsize=11, margin="0.11,0.07"];
     edge [fontname="Helvetica", fontsize=10];
     enter [label="derive: guard and activate context\nStart when starting from step zero"];
     start [label="Handle selection, set iteration,\ncall StartEach"];
     select [label="Read direction and group,\nrefresh rule maps if needed"];
     queries [label="Run requested turtle queries\nif the working tree needs interpretation"];
     rewrite [label="Try production candidates\nin traversal order"];
     decompose [label="Apply decomposition\nrecursively forward"];
     step [label="Call EndEach"];
     finish [label="Return tree\nEnd at the configured length"];
     enter -> start -> select -> queries -> rewrite -> decompose -> step -> finish;
     step -> start [constraint=false, label="next iteration"];
   }

The typed entry point acquires the system's execution guard and activates
its context. It copies the input to a working tree and calls ``Start``
when the starting step is zero. Each iteration handles selection and sets
the iteration number before ``StartEach``. It reads direction and group
after that hook, so hook updates affect the same iteration. The production
and decomposition maps are refreshed when group, direction, rule
revision, or the inheritance setting changes. If selected production rules
need turtle queries and the source has yet to be interpreted for this
step, query preparation runs before production. Forward decomposition
follows production and ``EndEach`` follows both. The loop checks
the stop request after the step and can stop on no match according to
the context setting. ``End`` runs when the derivation reaches the
configured length, including the early no-work path when it targets
that length.

Candidate order and captures
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The core selects the requested group's compatible rules first, then
the compatible group-zero rules for a nonzero group. ``RuleIndex``
buckets them by the class at the leading end of the predecessor for
the traversal direction. Wildcard candidates are added to each bucket
and inheritance can add superclass candidates to subclass buckets.
These buckets preserve selection order, so lookup narrows the search
while retaining rule priority.

``RuleExecution`` tries each candidate at the current position.
``MatchingRule`` uses the backend matching policy to check the
predecessor and contexts, apply the rule filter, and collect typed
captures. Old contexts use the input tree. New contexts use the
already-produced side of the destination. The scoped match retains the
traversal data needed by context queries during a body call, and nested
calls restore the outer scope. A candidate advances the cursor only
when the match fits the rewrite range and the body accepts it.
A body may decline, allowing the next candidate to run. An accepted
empty successor consumes the predecessor. If every candidate fails, the
input module is copied. Forward rewriting skips cut subtrees.

Decomposition and interpretation traverse forward. A successful
recursive rule traverses its successor at the next depth until the
depth limit, then emits those modules directly. Unmatched modules
go to the output or turtle. The native backend and Python backend
use the same traversal with their own argument and rule policies.
A Python host can also run imported native production rules through
the polymorphic rule interface. Decomposition and interpretation
groups use rules from their host backend.

See the `core derivation loop`_, `typed execution engine`_,
`rule index`_, and `typed rule matching`_. The `core derivation
tests`_, `rule index tests`_, `core matching tests`_, and `binding
tests`_ cover priority, directional traversal, captures, hooks, and
recursive rewriting.

Parallel production
~~~~~~~~~~~~~~~~~~~

Production uses workers when the requested worker count and the
source size both exceed one, every selected candidate advertises
parallel support, and the host accepts the source's argument layouts.
The source must contain no cuts and the production context must have
no pending buffered output at dispatch. An active debugger chooses
the debugger path before the worker check. Otherwise, a failed
condition selects the ordinary sequential rewrite.

A native rule needs explicit opt-in, a context-free, single-module
symbol or request predecessor, and no consider or ignore filter.
A rule that requires serial execution, such as a native rule wrapping
a Python callback, stays sequential. Both built-in hosts require
every module to carry native arguments or no argument block for
worker execution. This allows a Python host with only eligible
imported native production rules to use workers. Python's multicore
option requests an automatic worker count when the system has yet to
be configured with a count above one.

Workers rewrite disjoint ranges using the selected direction and
isolate the rule production buffer. Each range produces a local tree.
The engine joins those trees in source order, including for backward
rewrites. The work of hooks, query preparation, decomposition, and
rendering stays outside this worker path.

See the `typed execution engine`_, `parallel task runner`_, `native
rule eligibility`_, and `Python host eligibility`_. The `binding
tests`_ cover opt-in, mixed layouts, and Python callback fallback.
The `execution context tests`_ cover native parallel matching with an
inheritance override.

Interpretation and turtle dispatch
----------------------------------

.. graphviz::
   :caption: Integrated interpretation dispatch. The result depends on the entry point.
   :alt: The system prepares a working tree and turtle, then runs StartInterpretation, interprets rule output or direct commands, and runs EndInterpretation. Modules dispatch through their argument layout's adapter. The caller collects commands or retrieves the PlantGL scene.

   digraph interpret {
     graph [bgcolor="white", rankdir=TB, nodesep=0.26, ranksep=0.40];
     node [shape=box, style=rounded, fontname="Helvetica", fontsize=11, margin="0.11,0.07"];
     edge [fontname="Helvetica", fontsize=10];
     entry [label="Prepare working tree and turtle"];
     start [label="StartInterpretation\nand hook commands"];
     rules [label="Rewrite recursively and dispatch leaves"];
     direct [label="Dispatch source commands"];
     adapter [label="Select per-module argument adapter\nand run turtle commands"];
     end [label="EndInterpretation\nand hook commands"];
     tree [label="Collect command tree"];
     scene [label="Retrieve PlantGL scene"];
     entry -> start -> {rules direct};
     {rules direct} -> adapter -> end;
     end -> {tree scene};
     {rank=same; rules; direct;}
     {rank=same; tree; scene;}
   }

``SystemExecution`` selects forward interpretation candidates in
the active group and prepares the backend's turtle and optional rule
arguments. With a nonempty working tree, integrated interpretation
dispatches ``StartInterpretation``, runs its returned commands, and
begins the tree traversal. Without rules it dispatches the source
commands directly. With rules it dispatches modules at the leaves of
recursive rewriting as they are reached. It then dispatches
``EndInterpretation`` and its returned commands. The direct path
stops the turtle before the end hook. The rule path stops it after
the hook commands.

``TreeInterpreter`` selects a ``TurtleAdapter`` from each
module's argument layout, falling back to the system's adapter
when the module supplies none. The adapter exposes the fields needed
by the shared command dispatcher. Turtle query commands can write
results through that adapter to the active command module. This
per-module dispatch lets one interpreted tree contain both Python
and native storage. Public scene generation copies the source into
a working tree. Internal frame paths can retain query writes when
they interpret the working tree in place.

Integrated ``interpret`` collects a command tree as it runs the
turtle. ``sceneInterpretation`` returns the PlantGL scene from that
turtle. ``applyInterpretationRules`` rewrites a tree without
dispatching commands. ``renderScene`` and ``applyTurtleQueries``
run an existing command tree directly. Plotting can reuse a cached
scene supplied by the end-of-step or end-of-derivation hooks, and
invokes ``PostDraw`` after drawing.

See the `interpretation entry points`_, `command adapter`_, `typed
execution engine`_, and `plotting path`_. The `native interpretation
hook tests`_ verify commands returned by hooks. The `binding tests`_
exercise mixed argument layouts, query writes, scene caching, and
branching geometry.

.. _core derivation loop: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/lsystem.h
.. _typed execution engine: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/ruleexecution.h
.. _rule index: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/rulemap.cpp
.. _typed rule matching: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/lsysrule.h
.. _core derivation tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/core/lsystem.cpp
.. _rule index tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/core/ruleindex.cpp
.. _core matching tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/core/matching.cpp
.. _binding tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_cpp_bindings.py
.. _parallel task runner: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/parallelproduction.cpp
.. _native rule eligibility: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/cpp/lsysrule.h
.. _Python host eligibility: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/python/lsystem.cpp
.. _execution context tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_execution_context.py
.. _interpretation entry points: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/render/interpretation.h
.. _command adapter: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/render/axialtree.h
.. _plotting path: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/render/plot.h
.. _native interpretation hook tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_native_interpretation_hooks.py
