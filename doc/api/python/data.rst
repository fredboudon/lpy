Trees, modules and contexts
###########################

.. py:currentmodule:: openalea.lpy

Trees and modules
=================

.. py:class:: AxialTree([source])

   Sequence of parameterised modules with brackets encoding branches.
   Construct one from model text, a module, an iterable of modules, or
   another tree. To resolve declared names when parsing text, activate
   the model's context before constructing the tree.

   .. py:method:: __getitem__(index)

      An integer selects a :py:class:`ParamModule`. A slice creates a
      tree containing the selected range. A module borrowed by index can
      stay attached to earlier storage after editing or replacing the
      tree. Retrieve it again when you need the module at the current
      position.

   .. py:method:: append(module_or_tree)

      Append a module or another tree.

   .. py:method:: roots(filter=None)

      Return the indices of the roots.

   .. py:method:: parent(pos, filter=None)

      Return the parent index or ``None``.

   .. py:method:: children(pos, filter=None)
                  children(pos, edge_type, filter=None)

      Return child indices. With ``edge_type='+'``, return lateral child
      indices. With ``edge_type='<'``, return the direct child index or
      ``None``.

.. py:class:: Lstring(input=None, lsyscontext=None)

   Python convenience subclass of :py:class:`AxialTree`. Use
   :py:class:`AxialTree` directly for new code. Providing
   ``lsyscontext`` makes it current, so the caller must balance the
   activation when finished.

.. py:class:: ParamModule(name[, value, ...])

   A module with a name and a list of argument values. Use
   :py:meth:`Lsystem.makeModule` or :py:meth:`LsystemCpp.makeModule`
   to resolve the name and argument types within a system.

   .. py:attribute:: name

      Registered module name.

   .. py:attribute:: args

      List of the module's argument values. Use indexed assignment on the
      module or assign a new argument list to change the fields.

   .. py:method:: getParameterNames()

      Return the declaration's parameter names.

   .. py:method:: getParameter(name)

      Return a named parameter value.

   .. py:method:: setParameter(name, value)

      Set a named parameter value.

Execution contexts
==================

.. py:class:: LsysContext()

   Python-backend context. The context returned by
   :py:meth:`Lsystem.context` gives access to the model's namespace with
   ``context[name]``, assignment and membership tests.

   .. py:attribute:: turtle

      The Python model's PlantGL turtle, including its material palette
      and configured surfaces.

   .. py:method:: locals()

      Return the model's local namespace dictionary.

   .. py:method:: globals()

      Return the model's global namespace dictionary.

.. py:class:: LsysContextCpp()

   Native-backend context, available through :py:meth:`LsystemCpp.context`.

Both context classes can be activated with ``with context:``. They expose
these common controls.

.. py:attribute:: LsysContext.options
                  LsysContextCpp.options

   The context's :py:class:`LsysOptions`.

.. py:method:: LsysContext.declareModule(name, parameters=None)
               LsysContextCpp.declareModule(name, parameters=None)

   Declare a module with an optional iterable of parameter names. Return
   its module class.

.. py:method:: LsysContext.getIterationNb()
               LsysContextCpp.getIterationNb()

   Return the current iteration number.

.. py:method:: LsysContext.useGroup(group)
               LsysContextCpp.useGroup(group)

   Select the active rule group.

.. py:method:: LsysContext.stop()
               LsysContextCpp.stop()

   Request termination at the next stop check.

.. py:class:: LsysOptions()

   Collection of named settings. Use ``system.context().options`` to
   access the settings for a model.

   .. py:method:: setSelection(name, value)

      Store a choice using its label or numeric index. Return whether the
      setting and choice were found.

   .. py:method:: activate(name, value)

      Apply the given choice immediately. Return whether the setting and
      choice were found.

   .. py:method:: activateSelection(name)

      Apply the current selection for the named option and return whether
      the option was found.
