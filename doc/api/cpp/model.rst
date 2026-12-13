Compiled model helpers
======================

Generated model code includes ``<lpy/model/model.h>``. Include it explicitly
in a helper header. The public names below belong to ``lpy::model``.

* ``Module`` describes one symbol and its arguments. ``String`` groups
  modules into a successor or a sequence of turtle commands.
* ``Scalar`` represents a scalar value. ``Capture`` and ``Captures`` represent
  matched values and the collection used by context queries.
* ``HookTree`` and ``HookScene`` give callbacks access to the current tree
  and scene. Keep these views within the callback.

.. cpp:struct:: lpy::model::DerivationEvent

   The event passed by reference to a model hook. Read ``iteration`` for
   the current step. Inspect ``tree.size()`` after edits to get the current
   length. ``tree.at(i)`` reads a module, while ``tree.replace(i, module)``
   and ``tree.erase(i)`` edit the working tree.

.. doxygenfunction:: lpy::model::DerivationEvent::useGroup

Select the group for subsequent rule dispatch. ``forward()`` and
``backward()`` select direction. ``stop()`` requests an early stop.

.. doxygenfunction:: lpy::model::DerivationEvent::frameDisplay

Control display for the frame. In ``EndEach`` or ``End``, use
``makeScene()`` to create an empty scene or ``renderScene()`` to interpret
the current tree. Return the scene or call ``replaceScene(scene)`` to
publish it. See :ref:`compiled_cpp_models` for callback examples.
