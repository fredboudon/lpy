Rules and matching
##################

Predecessors and captures
=========================

The *strict predecessor* is the part of the rule header that matches
the modules to replace. For a sequence such as ``A(x) B(y)``, the
modules must be contiguous and in that order. Ordinary named module
patterns match a module name and an argument count. ``A(x)`` captures
the sole argument as ``x`` so the rule body can use it.

In ``A(a) < B(b) > C(c) --> M(a, b, c)``, only ``B`` is replaced.
``A`` and ``C`` are its left and right contexts. Captures from all
three modules are available to the successor.

.. doctest:: original-context

   >>> from openalea.lpy import Lsystem
   >>> system = Lsystem()
   >>> system.setCode(
   ...     "Axiom: A(1) B(2) C(3) B(4) A(5)\n"
   ...     "production:\n"
   ...     "A(a) < B(b) > C(c) --> M(a, b, c)\n"
   ... )
   >>> print(system.derive())
   A(1)M(1,2,3)C(3)B(4)A(5)

The second ``B`` has different neighbors and remains in the output.
A production rule can also delete a predecessor with an empty
successor, written as ``A -->`` or a body containing an empty
``produce`` statement.

Direction and new contexts
==========================

Production scans forward by default. Select the scan direction with
``forward()`` or ``backward()`` in a Python model, or use those
methods on ``system.context()`` from Python for either built-in
backend. A native model can set the direction on its derivation hook
event.

The ``<`` and ``>`` operators read from the source string in either
direction. A new left context (``<<``) reads from the output already
written to the left during a forward scan. A new right context
(``>>``) reads from the output already written to the right during a
backward scan. A header can have either new context and can combine it
with the ordinary source contexts.

This model includes separate rules for the two directions.
The forward rule reads ``D(11)`` already produced from ``A(1)``.
The backward rule reads ``E(13)`` already produced from ``C(3)``.
Both also capture ``a`` and ``c`` from the source string.

.. doctest:: new-contexts

   >>> from openalea.lpy import Lsystem
   >>> system = Lsystem()
   >>> system.setCode(
   ...     "Axiom: A(1) B(2) C(3)\n"
   ...     "production:\n"
   ...     "A(x) --> D(x + 10)\n"
   ...     "C(x) --> E(x + 10)\n"
   ...     "A(a) < D(d) << B(b) > C(c) --> M(a, d, b, c)\n"
   ...     "A(a) < B(b) >> E(e) > C(c) --> M(a, e, b, c)\n"
   ... )
   >>> print(system.derive())
   D(11)M(1,11,2,3)E(13)
   >>> system.context().backward()
   >>> print(system.derive())
   D(11)M(1,13,2,3)E(13)

Axial context and filters
=========================

The default ``String matching`` option is **As AxialTree**. Context
searches follow the tree's connections. In ``A[B]C``, ``A`` is
the left context of both ``B`` and ``C``, and ``C`` is the
direct axial successor of ``A``. Explicit brackets in a context
pattern can select branch structure. The other modes are **As
String** for flat traversal, **As Multi-level AxialTree** for
level-based traversal and **As Multiscale AxialTree** for scale-based
traversal.

An ``ignore:`` directive lets context searches skip the listed
module classes. ``consider:`` gives the classes to consider and
keeps brackets available for matching. Each filter applies to
subsequently declared rules until a new directive replaces it. Use
an empty ``ignore:`` or ``consider:`` to clear the filter. Context
queries inside a rule use its filter as well.

Here the filter lets the left context search pass over ``+``.
The ``+`` stays in the output because only ``B`` is rewritten.

.. doctest:: context-filter

   >>> from openalea.lpy import Lsystem
   >>> system = Lsystem()
   >>> source = "Axiom: A+B\nproduction:\n"
   >>> rule = "A < B --> C\n"
   >>> system.setCode(source + rule)
   >>> print(system.derive())
   A+B
   >>> system.setCode(source + "ignore: +\n" + rule)
   >>> print(system.derive())
   A+C

Cyclic contexts in Python
-------------------------

Call ``SetCyclicLsystem(True)`` in a Python model or
``system.setCyclic(True)`` on a Python-backed ``Lsystem`` to let
source context searches wrap at the ends. For ``Axiom: A B``,
``B < A --> C`` can use the final ``B`` as the left context of the
first ``A``. This also applies to ``InLeftContext`` and
``InRightContext``. Each search can traverse at most one revolution.
Strict predecessors and new contexts remain linear. Pass ``False``
to restore the default linear source contexts.

Pattern forms
=============

Python and C++ models share the following forms in supported matching
modes. Host expressions and capture values use the selected backend.

.. list-table::
   :header-rows: 1

   * - Form
     - Meaning
   * - ``A(1, -, n if n > 3)``
     - Requires ``1`` in the first field, ignores the second field's
       value and captures the third field if it satisfies the condition.
   * - ``A(*args)``, ``A(**kw)``
     - Collects positional arguments or named fields.
   * - ``*``
     - Matches any single module.
   * - ``or(A, B)``, ``x(A, 2, 4)``
     - Matches either alternative, or between two and four repetitions
       of the nested pattern, respectively.
   * - ``$A(m)``
     - Captures the whole ``A`` module as ``m``. Use ``$m`` in a
       successor to insert it.

The default ``Module matching`` option allows positional and keyword
packs, fixed values and constraints. The **Simple** mode uses names
and arity for ordinary module patterns. The intermediate mode allows
variadic arguments. **Module inheritance** is disabled by default.
Enabling it permits derived module classes when their parameters
are compatible.

Declare multi-character names with ``module`` before using them in
a rule. If Python code constructs ``ParamModule("Tip")`` dynamically,
write ``module Tip`` before ``Tip --> F`` so the header resolves
to the same single module.

Use ``InLeftContext`` or ``InRightContext`` in the rule body to
probe further into source context. Successful probes advance the
search on that side. A failed probe leaves the search position in
place. In Python, supply a dictionary to receive named captures.
Native code can use ``LpyCaptures`` for scalar captures and
``LpyPatternCaptures`` for structured captures, such as a whole
module or a variadic argument pack. A whole module capture is a
Python ``NodeModule`` with access to tree navigation or a C++
module value.

A standalone backend can implement a smaller set of matching forms.
The :doc:`minimal_backend` example implements fixed-arity named and
ignored fields and reports unsupported forms such as alternative
subpatterns and positional packs.

Groups and rule priority
========================

Within each rule section, a rule in the selected group takes
priority over rules in group zero. Within each group, L-Py tries
candidates in source order. The first successful rule wins, so
put specialized rules before general ones when both might match.

If a matching body finishes without a production, L-Py can try the
next candidate. This lets a conditional body decline to rewrite its
predecessor. An empty production is a successful deletion, and
``nproduce`` appends modules without returning from the body. If all
candidates fail, L-Py copies the current module into the output.

Write ``group 2:`` to put subsequent rules in group 2 and
``endgroup`` to direct subsequent rules to group zero. Declaring a
group leaves the active group unchanged. Select it with
``useGroup(2)`` in a Python model or
``system.context().useGroup(2)`` from Python with either backend.
In a native model's derivation hook, use ``event.useGroup(2)``.

The Python-backed system can import C++ production rules and
tries rules within the same group in their resulting order. It
adds imported rules after existing rules. The two backends can
share argument values that support conversion between their
representations. Native systems accept native rules. Decomposition
and interpretation rules are kept within their own backend.
