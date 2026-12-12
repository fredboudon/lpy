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


.. _FileSyntax_LSystem_Specific_Declaration:

L-System specific declaration
=============================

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
