File syntax
###########

LPy model files combine L-system declarations with host code in Python or
C++. The examples in this chapter use Python. See
:ref:`selecting_model_language` to choose a backend and
:ref:`compiled_cpp_models` for the C++ syntax.


.. _FileSyntax_Canvas_Of_LPy_File:

Canvas of L-Py file
===================

.. code-block:: python

    # pure python code
    def func():
       # python code
       nproduce lstring # it is possible to use the nproduce statement
                        # in this part of the file

    module A,B   # declaration of module name

    Axiom: lstring # declaration of axiom

    derivation length: int # default = 1
                           # number of derivation step to perform
    production: # beginning of production rules

    pattern :          # a production rule. Start with successor given as a pattern of module to replace
       python code     # rule core are pure python code with production statement
       produce lstring # production statement giving the new string pattern to produce

    # simple rules can be expressed this way
    pattern --> new_pattern

    homomorphism: # beginning of homomorphism rules.
                  # They are called before plotting the string or
                  # application of rule with query modules (?[PHUR])
    maximum depth: int # default = 1
                       # number of homomorphism recursive step to perform.
                       # should be defined only once

    decomposition: # beginning of decomposition rules.
                   # These rules are applied recursively after each production step
                   # usefull to decompose a module into a structure
    maximum depth: int # default = 1
                       # number of decomposition recursive step to perform.
                       # should be defined only once

    group: int  # all following rules will be assign to this group
                # to activate a group of rule see command useGroup
                # by default group 0 is active

    production: # again all types of rule can be defined
    homomorphism:
    decomposition:

    endgroup # following rules will be assign to default 0 group

    production: # again all types of rule can be defined
    homomorphism:
    decomposition:

    endlsystem # end of rules definition

    # pure python code is again possible


Rule headers
============

A rule header contains a predecessor and may include contexts from the
original string (< or >) and from the string
being produced (<< or >>). A header can use a new left context or a new right
context. For example, A(a) < D(d) << B(b) > C(c) matches B with original left
context A, newly produced left context D, and original right context C.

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

A module declaration can list names, parameter names and aliases. Attributes
after the colon apply to the whole declaration line. LPy reads nested
expressions in attribute values with its Python fragment reader.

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
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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
     - Limits matching to the listed symbols.
   * - ``ignore: name``
     - Skips the listed symbols during matching.
   * - ``group id:``
     - Assigns subsequent rules to a group. Group zero provides fallback
       rules. Use ``useGroup`` to activate another group.
   * - ``Axiom: Lstring``
     - Declares the axiom.
   * - ``produce Lstring``
     - Produces an L-string and returns from the rule.
   * - ``nproduce Lstring``
     - Produces an L-string and continues the rule.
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
     - Returns to rule group zero.
   * - ``endlsystem``
     - Ends the declaration of L-system rules.
