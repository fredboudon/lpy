Python module argument pitfalls
###############################

Mutable values in the axiom
===========================

A Python module argument can be an ordinary Python object. When a rule
emits that object again, the old and new modules refer to the same
object. Editing it in place can also change the object stored in the axiom.

.. doctest:: mutable-axiom

   >>> from openalea.lpy import Lsystem
   >>> system = Lsystem()
   >>> source = """
   ... module Tip(state)
   ... Axiom: Tip({"age": 0})
   ... derivation length: 2
   ... production:
   ... Tip(state):
   ...     state["age"] += 1
   ...     produce Tip(state)
   ... """
   >>> system.setCode(source)
   >>> system.derive()[0].args[0]["age"]
   2
   >>> system.axiom[0].args[0]["age"]
   2

Copy the argument before modifying it. A shallow copy suffices for the
flat dictionary above. Use ``copy.deepcopy`` when the state contains
nested mutable values that the rule edits.

.. doctest:: mutable-axiom

   >>> system.setCode(source.replace('    state["age"]', '    state = state.copy()\n    state["age"]'))
   >>> system.derive()[0].args[0]["age"]
   2
   >>> system.axiom[0].args[0]["age"]
   0

Dynamically produced names
==========================

Declare a multi-character module name in the model before referring to it
in rule text. The Python call ``ParamModule("Twig")`` constructs one
module named ``Twig``. An undeclared ``Twig`` in a pattern can be parsed
as individual letters. Declare ``module Twig`` so the dynamically
created module and the pattern resolve to the same name. See
:doc:`filesyntax` for module declarations and dynamic production.
