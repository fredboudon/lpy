L-systems
#########

.. _LSystems_Introduction:

Introduction
============

Lindenmayer introduced L-systems to describe how multicellular organisms
develop. The same formalism can describe the development of plants. In a
plant model, each *module* represents a component and its state. A rule can
replace an apex with an internode and a new apex, for example.

An L-system starts from an initial string of modules called the *axiom*.
Each *derivation step* scans the source string and rewrites it according to
the production rules. Ordinary production rules read their predecessor and
contexts from the source for that step. Modules produced in that step can
themselves be rewritten on the next step. Rules with an explicit new
context can also inspect the already produced portion of the current
step's output.

.. _LSystems_String_Representation:

String representation
=====================

A module has a name and optional arguments. ``A(10)`` could represent an
apex aged 10 and ``I(20, 3)`` an internode with length 20 and radius 3.
A sequence of modules is called an *L-string*. Square brackets mark
branches. In ``A[B]C``, ``B`` is on a lateral branch attached to ``A``
and ``C`` continues the main axis after ``A``.

.. _LSystems_Geometric_Representation_Of_The_String:

Geometric representation
========================

L-Py turns a string into geometry by reading its modules in order with a
turtle. For example, ``F(length)`` draws a segment and moves the turtle
forward, and ``+`` and ``-`` turn it in opposite directions. A branch
saves the turtle state at ``[`` and restores it at ``]``, so the main
axis can continue from its original position and orientation.

See :doc:`turtleBasic` for turtle state and movement and :doc:`helpcard`
for the predefined symbols.

.. _LSystems_Rules:

Rules
=====

A rule has a *predecessor*, the pattern it matches and replaces, and a
*successor*, the replacement string. In ``I(length) --> I(length + 1)``,
``length`` captures the predecessor's argument, then the successor uses
it to compute the new length.

A rule can also require neighboring modules. In ``I < A --> I A``, the
preceding ``I`` is a condition for replacing ``A``. The replacement is
applied only to the matched ``A``. The neighboring ``I`` remains
available for its own rule. Modules without a successful production
are copied into the next string.

*Production* rules describe development. *Decomposition* rules expand
modules after a production step. *Interpretation* rules map modules to
their geometric representation, often by producing turtle commands.
Decomposition and interpretation can run recursively up to their
respective maximum depths.

Start with :doc:`tutorial` or see :doc:`rules-and-matching` for
pattern syntax, matching direction, filters, and rule groups.
