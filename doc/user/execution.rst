Model execution and rendering
#############################

Both built-in backends start with an axiom, a tree of modules with their
arguments. Step zero is the stored axiom. Call ``derive()`` to start at step
zero and request the model's ``derivation length:`` steps. To continue from
the tree after step two, call ``derive(tree, 2, 1)`` to run step three. See
:doc:`python-usage` for loading and iterating over trees.

Derivation lifecycle
====================

L-Py calls model hooks at the following points. Define only the hooks your
model needs.

.. list-table::
   :header-rows: 1

   * - Hook
     - When it runs
   * - ``Start``
     - At the start of a derivation from step zero. It sees iteration 1
       and can stop the run before the first step.
   * - ``StartEach``
     - Before each step, with that step's one-based iteration number.
       Group and direction changes made here apply immediately to the step.
   * - ``EndEach``
     - After production and decomposition for the step. A stop requested
       during the step takes effect after this hook.
   * - ``End``
     - When the completed step number equals the configured derivation
       length, including a stop requested during that final step.
   * - ``StartInterpretation``, ``EndInterpretation``
     - Around interpretation of a nonempty tree. The hooks can supply
       turtle commands before and after the tree's commands.
   * - ``PostDraw``
     - After a successful call to the plotter.

Production rewrites the working tree in the current direction.
Decomposition then traverses the result forward and recursively expands
matching modules up to the decomposition section's ``maximum depth:``.
With ``LsystemCpp`` you can also call ``decompose(tree)`` directly. By default the axiom is
stored as defined. Enabling ``Axiom decomposition`` makes L-Py decompose it
when assigning it. Set the option before initialising an axiom or assign
the axiom again to apply it.

``Early return when no matching`` is disabled by default. When enabled,
derivation stops after the first step in which neither production nor
decomposition matches. If the tree is empty or the system has no rules,
the option skips the step loop. In that case a request ending exactly at
the configured derivation length still runs ``End``. A nonempty model
without rules can run step hooks with the option disabled.

Python models
-------------

``Start`` and ``StartEach`` may take the working tree and return a replacement
tree. ``EndEach`` and ``End`` may take the tree and, optionally, the scene.
Return a replacement tree, a PlantGL scene, or a ``(tree, scene)`` pair.
A bare return or ``None`` supplies no explicit replacement. In a pair,
``None`` in the tree slot keeps the tree, and ``None`` in the scene slot
clears the cached scene. A scene argument is ``None`` when the frame is
disabled. Interpretation hooks optionally accept the turtle, or the
turtle and tree. Use ``produce`` or ``nproduce`` in these hooks to emit commands.

.. doctest:: lifecycle

   >>> from openalea.lpy import Lsystem
   >>> model = Lsystem()
   >>> model.setCode("""
   ... events = []
   ... def Start():
   ...     events.append(("start", getIterationNb()))
   ... def StartEach():
   ...     events.append(("before", getIterationNb()))
   ... def EndEach():
   ...     events.append(("after", getIterationNb()))
   ... def End():
   ...     events.append(("end", getIterationNb()))
   ... module Bud(length), Segment(length)
   ... Axiom: Bud(1)
   ... derivation length: 1
   ... production:
   ... Bud(length) --> Segment(length + 1)
   ... decomposition:
   ... Segment(length) --> F(length)
   ... """)
   >>> str(model.derive())
   'F(2)'
   >>> model.context()["events"]
   [('start', 1), ('before', 1), ('after', 1), ('end', 1)]

C++ models
----------

A native hook can take a ``DerivationEvent&``. Use the event to inspect or
edit its tree, change group or direction, stop the run, or work with the
current frame scene. ``EndEach`` and ``End`` can also take a ``HookScene`` as a
second parameter. To replace the scene, return a ``HookScene`` or call
``event.replaceScene(...)``. The interpretation hooks may return a
``lpy::model::String`` of commands. See :ref:`C++ interpretation hook returns <cpp-interpretation-hook-returns>`
for an example. Event tree and scene views are valid during the callback.

Execution context and options
=============================

The context carries group, direction, current iteration, options, and
backend-specific state. Use ``system.context()`` from Python or
``system.executionContext()`` from a C++ host using the shared API.
``context.stop()`` requests an early stop. Inside a Python model use
``Stop()`` and in a native model use ``event.stop()``. After an early return,
resume with the returned tree and last completed iteration.

``context.options.setSelection(name, value)`` stores a choice for the next
activation. Use ``activate(name, value)`` to select and apply it, or
``activateSelection(name)`` to apply the choice already stored. Call these
on the options of the active context. With either Python-visible system,
``with system.context():`` activates that context for a block. Execution
methods restore the previous context on return and on exception.

Both backends offer ``Module matching``, ``Module inheritance`` and
``String matching``. An explicit context selection overrides the matching
engine's default until that context exits. The Python backend also exposes
options such as ``Compiler`` and ``Turtle in Interpretation rules``. Studio
exposes Python model options in its configuration panel.

A guarded operation such as derivation, rendering or reloading rejects
another guarded call on the same system while it is running. Use the
scene API provided by a hook when you need the frame during a callback.
The active context and module registry are shared across the process.
Coordinate concurrent host calls externally.

Trees, turtle commands and scenes
=================================

The derived tree represents model state. Interpretation transforms it
into drawing commands, such as ``F`` and rotations, and can recursively
expand rule results up to the interpretation section's ``maximum depth:``.
Use these entry points to inspect or render a tree.

.. list-table::
   :header-rows: 1

   * - Operation
     - Effect
   * - ``interpret(tree)``
     - Runs the interpretation hooks and turtle and returns the command
       tree. Turtle queries can update arguments during traversal.
   * - ``applyInterpretationRules(tree)``
     - Returns the recursively rewritten tree. Skips interpretation hooks
       and turtle execution.
   * - ``sceneInterpretation(tree)``
     - Interprets a working copy and returns a PlantGL scene. A Python
       argument that is itself a mutable object can still be shared.
   * - ``renderScene(commands)``
     - Draws already prepared turtle commands and returns a PlantGL scene.
   * - ``applyTurtleQueries(commands)``
     - Executes already prepared commands and fills query arguments in
       the provided tree.
   * - ``plot(tree)``
     - Interprets and sends the scene to the plotter, then invokes ``PostDraw``.

When a derivation hook supplies a scene, ``getLastComputedScene()``
returns it, including an explicitly empty scene. ``End`` with no replacement
preserves a scene supplied by ``EndEach``. The cache is reset at the
start of a derivation call and before each step. ``plot(tree, True)``
reuses the cache when present. ``sceneInterpretation(tree)`` can build a
scene in a script without opening a window.

.. doctest:: rendering

   >>> from openalea.lpy import Lsystem
   >>> model = Lsystem()
   >>> model.setCode("""
   ... module Bud(length)
   ... Axiom: Bud(1)
   ... production:
   ... Bud(length) --> Bud(length + 1)
   ... interpretation:
   ... Bud(length) --> F(length) GetPos(0, 0, 0)
   ... """)
   >>> tree = model.derive()
   >>> tree[0].name, tree[0].args
   ('Bud', [2])
   >>> len(model.sceneInterpretation(tree))
   1
   >>> commands = model.applyInterpretationRules(tree)
   >>> commands[1].args
   [0, 0, 0]
   >>> model.applyTurtleQueries(commands)
   >>> tuple(float(value) for value in commands[1].args)
   (0.0, 0.0, 2.0)

See :doc:`turtleBasic` for drawing commands and :doc:`turtleAdvanced` for
turtle queries and backend-specific argument types.

.. _lpy-frame-capture:

Animate and record frames
=========================

Both backends can display a derivation using the registered plotter.
For example, ``system.animate(0.1)`` starts at the axiom and requests a
tenth of a second between frames. To save frames instead, call
``system.record("growth-")`` with a writable destination. The plotter
receives a numbered PNG filename for the initial view and for each step.
If a hook skips a refresh, that step saves the previous view. A stop
request during a step takes effect after its image is processed.

Rendering from the working tree updates query arguments such as ``GetPos``
for the next step. A hidden frame or a cached scene bypasses that
interpretation, so the query values from the step remain unchanged.
See :py:func:`openalea.lpy.registerPlotter` for the required callbacks.
