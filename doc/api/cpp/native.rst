Native runtime
==============

Include ``<lpy/cpp/lsystem.h>`` and link ``LPy::cpp``.

.. cpp:class:: lpy::cpp::Lsystem

   A system for compiled C++ models. Default construction creates a system
   without a model. The filename constructor calls ``read(filename)``.
   ``setCode(source)`` compiles an in-memory model. Both loading paths
   require a working compiler. A failed reload keeps the last valid model.

   ``derive()`` starts with the axiom and returns a
   :cpp:class:`lpy::core::AxialTree`. The mutable and const ``context()``
   overloads return references owned by the system. Keep the system alive
   while using them. To handle several languages, register the class with
   the loader described in :doc:`core`.

.. doxygenfunction:: lpy::cpp::Lsystem::setProductionRuleParallelizable

Select a production by its zero-based index within a group. Pass ``false``
as the last argument to withdraw permission. Only enable independent rule
bodies. The thread count and the eligibility of the whole step still
determine whether workers run. See :doc:`/developer/execution-and-rendering`.

Use ``addProductionRule``, ``addDecompositionRule`` or
``addInterpretationRule`` with a native rule and an optional group number
to extend a system in memory. The default group is zero.
