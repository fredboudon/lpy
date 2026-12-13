Loading and running systems
###########################

.. py:module:: openalea.lpy

Model loading
=============

.. py:function:: load_model(filename)

   Read the model at a string or path-like path and construct the selected
   :py:class:`Lsystem` or :py:class:`LsystemCpp`. See
   :ref:`selecting_model_language` for header and extension precedence.

.. py:class:: Lsystem([filename[, globals]])

   Create an empty Python-backed system or load a model from a filename.
   The optional dictionary overrides ``extern`` values and provides
   values for model initialisation.

   .. py:method:: read(filename, parameters={})

      Load a Python model from a filesystem path string.

   .. py:method:: setCode(code, parameters={}, debug=False)

      Load model source from a string. With ``debug=True``, return the
      generated Python source. Otherwise return ``None``.

   .. py:method:: context()

      Return the model's :py:class:`LsysContext`.

.. py:class:: LsystemCpp([filename])

   Create an empty native system or load a C++ model. The filename can
   be a string or path-like object. A compatible runtime compiler is
   needed to load native model code.

   .. py:method:: read(filename)

      Load a model from a string or path-like path.

   .. py:method:: setCode(code)

      Compile model source from a string and return ``None``.

   .. py:method:: context()

      Return the model's :py:class:`LsysContextCpp`.

   .. py:method:: simulate(iterations=None)

      Derive from the axiom and return its interpretation as an
      :py:class:`AxialTree`. The default count is the derivation length.

Derivation and rendering
========================

Both classes provide the following operations. Rules and callbacks run in
the model's own backend. See :doc:`../../user/execution` for lifecycle and
scene-cache behavior.

.. py:attribute:: Lsystem.axiom
                  LsystemCpp.axiom

   The starting :py:class:`AxialTree`.

.. py:attribute:: Lsystem.derivationLength
                  LsystemCpp.derivationLength

   The default number of derivation steps.

.. py:method:: Lsystem.makeModule(name, *values)
               LsystemCpp.makeModule(name, *values)

   Construct a parameterised module using the system's declarations and
   backend argument representation. Return a :py:class:`ParamModule`.

.. py:method:: Lsystem.derive()
               Lsystem.derive(iterations)
               Lsystem.derive(tree[, iterations])
               Lsystem.derive(workstring, starting_iter, nb_iter, previouslyinterpreted=False)
               LsystemCpp.derive()
               LsystemCpp.derive(iterations)
               LsystemCpp.derive(source[, iterations])
               LsystemCpp.derive(workstring, starting_iter, nb_iter, previouslyinterpreted=False)

   Run production and decomposition and return an :py:class:`AxialTree`.
   An omitted tree defaults to the axiom and the default count is
   ``derivationLength``. For the last overload on each class, supply the
   tree after ``starting_iter`` completed steps and the number of further
   steps. Set ``previouslyinterpreted`` if turtle-dependent production
   queries are already filled for the first step.

.. py:method:: Lsystem.derivations([stop])
               Lsystem.derivations(start, stop[, step])
               LsystemCpp.derivations([stop])
               LsystemCpp.derivations(start, stop[, step])

   Return an :py:class:`LsystemIterator`. The default start is step zero,
   the default stop is ``derivationLength``, and the default interval
   is 1. The iterator yields the stop step if the interval reaches it
   exactly.

.. py:method:: LsystemCpp.decompose(source)

   Return the recursively decomposed :py:class:`AxialTree`.

.. py:method:: Lsystem.interpret(tree)
               LsystemCpp.interpret(source)

   Run interpretation hooks, rules and turtle commands. Return the command
   tree as an :py:class:`AxialTree`.

.. py:method:: Lsystem.sceneInterpretation(tree)
               LsystemCpp.sceneInterpretation(source)

   Interpret a working copy of the input and return a PlantGL scene.

.. py:method:: Lsystem.applyInterpretationRules(source)
               LsystemCpp.applyInterpretationRules(source)

   Return the tree rewritten with interpretation rules alone.

.. py:method:: Lsystem.applyTurtleQueries(commands)
               LsystemCpp.applyTurtleQueries(commands)

   Execute the commands and populate turtle queries in the supplied
   :py:class:`AxialTree`. Return ``None``.

.. py:method:: Lsystem.renderScene(commands)
               LsystemCpp.renderScene(commands)

   Execute the turtle commands on a working copy of the input and return
   a PlantGL scene.

.. py:method:: Lsystem.plot(lstring, checkLastComputedScene=False)
               LsystemCpp.plot(source, checkLastComputedScene=False)

   Send the interpreted scene to the plotter. If requested, reuse the
   cached scene when it is available.

.. py:method:: Lsystem.getLastComputedScene()
               LsystemCpp.getLastComputedScene()

   Return the cached PlantGL scene from derivation or ``None``.

.. py:method:: Lsystem.animate([dt])
               LsystemCpp.animate([dt])

   Display the initial frame and advance through the derivation. Return
   the final tree. Supply a time interval in seconds to pace the frames.

.. py:method:: Lsystem.record(prefix, suffix="png")
               LsystemCpp.record(prefix, suffix="png")

   Save the initial view and a numbered image for each step using the
   plotter. Return ``None``. See :ref:`lpy-frame-capture`.

Iteration
=========

.. py:class:: LsystemIterator(lsystem, start=0, stop=None, step=1)

   Iterate over trees from step ``start`` through ``stop`` at the
   given step interval. Pass either system type. Step zero is the
   axiom. If ``stop`` is ``None``, use the system's derivation length.

   .. only:: local_api

      .. automethod:: openalea.lpy.LsystemIterator.__next__
         :no-index:

         Return the next derivation tree or raise ``StopIteration``.

Plotter callbacks
=================

.. py:function:: registerPlotter(plotter)

   Install a process-wide plotter object. Supply ``plot(scene)`` for
   display, ``selection()`` and ``waitSelection(message)`` for viewer
   selection, and ``save(filename, format)`` for frame export when your
   application uses those operations. The optional ``showMessage(text)``
   callback receives status updates during stepped interpretation. An empty
   string clears the message.

.. py:function:: cleanPlotter()

   Clear the custom plotter and its callbacks.
