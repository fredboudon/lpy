Using L-Py from Python
######################

Load a model
============

Use ``load_model(path)`` when a script should accept either model
language. It returns an ``Lsystem`` for a Python model or an
``LsystemCpp`` for a C++ model. The ``%language:`` header takes
precedence over the file extension. With no header, ``.lpy`` selects
Python and ``.lcpp`` selects C++. See :ref:`selecting_model_language`
for the complete dispatch rules.

.. code-block:: python

   from openalea.lpy import load_model

   system = load_model("branching.lcpp")
   tree = system.derive()
   scene = system.sceneInterpretation(tree)

Download :download:`branching.lcpp <../../share/examples/lcpp/branching.lcpp>`
and its :download:`Python driver <../../share/examples/lcpp/branching.py>`
to try this workflow. Loading a C++ model requires a compatible C++17
compiler at runtime. The Python script runs the model on the native backend.

Use ``Lsystem("model.lpy")`` or ``LsystemCpp("model.lcpp")`` to select
the backend explicitly. To compile an in-memory model, create an empty
system and call ``system.setCode(source)``. To reload from a file, call
``system.read(filename)``. A failed read or compile keeps the previously
loaded model. Language declarations conflicting with the explicit class
are rejected.

Set model parameters
====================

Python models can declare defaults with ``extern(...)``. Pass overrides as
the second argument to ``Lsystem(filename, parameters)`` or
``system.setCode(source, parameters)``. The same overrides can supply
initial values for Studio-managed graphical parameters. The Python
context exposes the model namespace through a mapping interface.

.. doctest:: python-model

   >>> from openalea.lpy import Lsystem
   >>> source = """
   ... extern(initial_length=1)
   ... growth = 2
   ... module Shoot(length)
   ... Axiom: Shoot(initial_length)
   ... derivation length: 2
   ... production:
   ... Shoot(length) --> Shoot(length + growth)
   ... interpretation:
   ... Shoot(length) --> F(length)
   ... """
   >>> system = Lsystem()
   >>> system.setCode(source, {"initial_length": 3})
   >>> system.axiom[0].args
   [3]
   >>> context = system.context()
   >>> context["growth"]
   2
   >>> context["growth"] = 4
   >>> system.derive()[0].args
   [11]

The axiom expression runs at model load. Updating a namespace binding
afterward changes later evaluations. To change values already embedded
in the axiom, reload with new parameters or assign ``system.axiom``.
Use fresh values or copy mutable arguments when a rule should preserve
the values in prior trees. See :doc:`subtelties` for an example.

The native binding exposes a context for execution controls and options.
The Python parameter dictionary and namespace mapping are specific to
the Python backend. Set initial native values in model code or construct
an axiom with ``system.makeModule(name, ...)`` and ``AxialTree``.

Inspect Studio parameters
=========================

For a Python model saved with Studio parameters,
``LsystemParameters(system)`` reads its graphical and scalar parameter
categories, palette and execution settings. The generated Python code
contains the initialisation section that can be saved with a Python model.

.. code-block:: python

   from openalea.lpy import Lsystem
   from openalea.lpy.lsysparameters import LsystemParameters

   system = Lsystem("model.lpy")
   params = LsystemParameters(system)
   print(list(params.get_category_names()))
   initialisation_code = params.generate_py_code()

Append ``initialisation_code`` after ``endlsystem`` when writing model
source with no existing initialisation section. When updating a saved
model, replace its previous section.

Work with trees
===============

Both systems expose ``axiom``, ``derivationLength``, ``derive()`` and
``derivations()``. A derived ``AxialTree`` can be indexed and iterated
over. Use a module's ``name`` and ``args`` to inspect its contents.
Use ``with system.context():`` when creating trees from text containing
model-specific module names. Calls such as ``derive()`` manage the
system context for the operation.

``derivations()`` yields step zero and the intermediate trees through
the configured derivation length. ``derivations(stop)`` sets the last
step. ``derivations(start, stop, step)`` selects a starting step and
interval, including ``stop`` when the interval reaches it exactly.
See :doc:`execution` for resuming a partial derivation and for hook order.

.. doctest:: python-model

   >>> [tree[0].args[0] for tree in system.derivations()]
   [3, 7, 11]
   >>> first = system.derive(1)
   >>> last = system.derive(first, 1, 1)
   >>> last[0].args
   [11]
   >>> [command.name for command in system.interpret(last)]
   ['F']
   >>> scene = system.sceneInterpretation(last)
   >>> len(scene)
   1

Call ``sceneInterpretation(tree)`` to obtain a PlantGL scene for analysis
or export. To display the geometry using the configured plotter, call
``system.plot(tree)``. To inspect turtle commands or run a query before
rendering, follow :doc:`turtleAdvanced`.
