File syntax
###########

L-Py model files combine shared L-system syntax with host code. Both
built-in backends recognize module declarations, the axiom, rule
sections and rule headers. The backend evaluates argument expressions
and executes rule bodies in its own language.

Model language
==============

Use ``openalea.lpy.load_model(path)`` to select the backend when opening
a model from Python. The file suffix selects Python for ``.lpy`` and
C++ for ``.lcpp``. An explicit ``%language: python`` or
``%language: cpp`` header takes precedence and allows other extensions.

Place the header on its own line before model code. Blank lines and
leading comments, including an optional L-Py version tag, can precede
it. A second header gives a duplicate declaration error on its own
line. A suffix that the loader cannot recognize requires a header.
The explicit ``Lsystem`` and ``LsystemCpp`` classes keep their chosen
backend and reject a conflicting language header. These diagnostics
use the original model line numbers. For example, an ``ignore +``
on line 4 of a ``.lcpp`` file reports ``line 4: Cannot find ':' after
ignore`` even when its first line is ``%language: cpp``.

This file loads as Python even when named ``growth.lcpp``.

.. doctest:: model-language

   >>> from pathlib import Path
   >>> from tempfile import TemporaryDirectory
   >>> from openalea.lpy import Lsystem, load_model
   >>> with TemporaryDirectory() as directory:
   ...     model_path = Path(directory) / "growth.lcpp"
   ...     _ = model_path.write_text(
   ...         "%language: python\n"
   ...         "length = 3\n"
   ...         "Axiom: F(length)\n",
   ...         encoding="utf-8",
   ...     )
   ...     system = load_model(model_path)
   >>> type(system) is Lsystem
   True
   >>> system.axiom[0].args
   [3]

See :ref:`selecting_model_language` for loading and
:ref:`compiled_cpp_models` for native compilation.

.. _FileSyntax_Canvas_Of_LPy_File:

Model layout
============

This Python model shows how L-Py declarations and host code fit together.

.. code-block:: text

   %language: python
   initial_length = 1

   module Apex(age), Internode(length)
   Axiom: Apex(initial_length)
   derivation length: 3

   production:
   Apex(age):
       new_age = age + 1
       produce Internode(age) Apex(new_age)

   interpretation:
   maximum depth: 1
   Internode(length) --> F(length)
   endlsystem

Here ``module``, ``Axiom:`` and the section names are directives.
In ``Apex(initial_length)``, the name and argument list form an
L-Py module expression. The argument ``initial_length`` is Python.
Similarly, ``new_age = age + 1`` is a Python statement and
``produce Internode(age) Apex(new_age)`` is L-Py syntax embedded
in the Python body. A C++ model instead uses C++ expressions and
statements in those positions and may use typed declarations such
as ``module Apex(int age), Internode(double length)``.

Use ``-->`` for a rule with a successor expression alone. A header
ending in ``:`` introduces a body. ``endlsystem`` closes the rule
sections and allows host code after them.


Rule headers
============

A rule header contains a predecessor and may include contexts from the
original string (``<`` or ``>``) and from the string
being produced (``<<`` or ``>>``). A header can use a new left context or a new right
context. For example, ``A(a) < D(d) << B(b) > C(c)`` matches ``B`` with
original left context ``A``, newly produced left context ``D`` and
original right context ``C``. See :doc:`rules-and-matching` for the
meaning of contexts and captures.

The declarative grammar covers the first line of production, decomposition
and interpretation rules, including block, arrow and static forms.

.. literalinclude:: rule_header.lark
   :language: text

LPy resolves module names using the active module table and interprets the
arguments. Angle brackets inside arguments and quoted strings belong to the
fragment. Square brackets at the top level are LPy branch symbols.

With Lark installed, run the check from the repository root.

.. code-block:: console

    python test/check_lpy_grammars.py --grammar rule_header

The C++ parser uses a production table generated from the context rules
above. It uses LPy's fragment reader and keeps the table in the source tree
so building LPy requires no Lark installation. After changing the context
rules, run the same command with ``--write`` to regenerate the table.

Omit the grammar selector to check all five tables in a single run.

The check scans candidate rule lines in tracked LPy files without executing
the models. It reports context forms, terminators and rejected candidates
with their source locations.

Rule bodies
===========

A Python rule body can contain LPy productions, module string expressions
and context queries. The grammar describes these constructs and delegates
their payloads to the module string and pattern readers.

.. literalinclude:: rule_body.lark
   :language: text

The C++ translation table is included in the sources. With Lark installed,
check the table with the following command or add ``--write`` to regenerate it.

.. code-block:: console

    python test/check_lpy_grammars.py --grammar rule_body

Module declarations
===================

A module declaration can list names, parameter names and aliases. For
example, ``module Apex(age), Terminal = Apex`` declares a module and
an alias for it. Attributes after the colon apply to the whole declaration
line. The selected backend evaluates its attribute expressions.

.. literalinclude:: module_declaration.lark
   :language: text

The C++ parser shares the generated syntax between the module directive and
the declaration list accepted by the context API. The verification script
checks the table and scans tracked LPy sources. With Lark installed, run it
with ``--write`` to regenerate the table.

.. code-block:: console

    python test/check_lpy_grammars.py --grammar module_declaration

Module strings
==============

Axioms, production successors and matching patterns share the module
string reader. LPy resolves each module using the longest active name in
the current module table. The grammar consumes resolved module classes
and distinguishes ordinary arguments, module capture in a pattern (for
example, ``$A(captured)``), and variable insertion in a production
(``$captured``). It also describes the optional label used by the
CPFG surface shorthand, such as ``~l(2)``.

.. literalinclude:: module_string.lark
   :language: text

The generated syntax table is part of the C++ sources. With Lark
installed, run the following command to check the table and the grammar.
Add ``--write`` to regenerate the table.

.. code-block:: console

    python test/check_lpy_grammars.py --grammar module_string

Comparing scanner tokens on repository examples
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

With Lark and a current LPy build available to the same Python interpreter,
run the comparison from the repository root.

.. code-block:: console

    python test/compare_lpy_example_tokens.py

The checker loads the tracked examples in ``doc``, ``models`` and ``share``
in separate processes using a temporary copy of the repository files.
You can also pass individual repository-relative ``.lpy`` paths. The checker
sets ``LPY_PARSER_TRACE`` to a temporary file for each process. LPy appends
the module-string and rule-body tokens and their C++ actions to that file.
The checker replays those tokens in Lark and reports different actions
or rejected streams. It compares traces collected before a load failure
and reports those failures separately.

.. _FileSyntax_LSystem_Specific_Declaration:

L-System specific declaration
=============================

The declarative grammar describes directive keywords and the shape of their
payloads. Section transitions and evaluation of payloads are handled by LPy.

.. literalinclude:: lsystem_directives.lark
   :language: text

The C++ parser uses a table generated from this grammar. The table is checked
into the source tree and requires no Lark installation when building or using
LPy. With Lark installed, check the table or regenerate it after grammar
changes with the following commands.

.. code-block:: console

    python test/check_lpy_grammars.py --grammar lsystem_directives
    python test/check_lpy_grammars.py --grammar lsystem_directives --write

.. list-table::
   :header-rows: 1

   * - Declaration
     - Purpose
   * - ``%language: python`` or ``%language: cpp``
     - Selects the backend when loading the model.
   * - ``module name``
     - Declares a module.
   * - ``consider: name``
     - Makes only the listed symbols visible to the affected context searches.
   * - ``ignore: name``
     - Skips the listed symbols in the affected context searches.
   * - ``group id:``
     - Assigns subsequent rules to a group. Group zero provides fallback
       rules. Use ``useGroup`` to activate another group.
   * - ``Axiom: Lstring``
     - Declares the axiom.
   * - ``produce Lstring``
     - Produces an L-string and returns from the rule.
   * - ``nproduce Lstring``
     - Appends an L-string to the production and continues the rule.
   * - ``derivation length: value``
     - Sets the number of derivation steps. The default is one.
   * - ``production:``
     - Starts the production rules.
   * - ``homomorphism:`` or ``interpretation:``
     - Starts the interpretation rules.
   * - ``decomposition:``
     - Starts the decomposition rules.
   * - ``maximum depth:``
     - Sets the recursion limit for decomposition or interpretation.
       The default is one.
   * - ``endgroup``
     - Assigns subsequent rules to group zero.
   * - ``endlsystem``
     - Ends the declaration of L-system rules.
