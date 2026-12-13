Core trees and model loading
============================

Include ``<lpy/core/axialtree.h>`` for the result of a derivation.

.. cpp:class:: lpy::core::AxialTree

   An ordered sequence of parameterised modules. Brackets occupy positions
   in that sequence. Use axial navigation to follow branches. Reacquire
   iterators after editing the tree.

.. doxygenfunction:: lpy::core::AxialTree::count(const std::string &name) const

.. doxygenfunction:: lpy::core::AxialTree::count(const std::string &name, std::size_t arity) const

The first overload counts all modules with that name. The second also
requires the specified number of arguments. In ``A(1) A(2,3) B``,
``count("A")`` is two and ``count("A", 1)`` is one.
The module overload also tests name and arity, without comparing values.
The ``find`` overloads return an iterator to the first match or the tree's
``end()`` if none exists.

.. cpp:class:: lpy::core::ParamModule

   A module with a class and argument record. Use ``name()`` for its symbol
   and ``size()`` for its arity. The record's layout determines how the
   backend reads or writes values. See :doc:`/extension/adapters`.

Include ``<lpy/core/model_loader.h>`` for dispatch.

.. cpp:class:: lpy::core::Lsystem

   Common base of the concrete systems. The registry returns an owning
   pointer to this base by default. Choose a concrete backend to access
   host-specific services.

.. cpp:class:: template<class Result = std::unique_ptr<lpy::core::Lsystem>> lpy::core::ModelLoaderRegistry

   An application-local mapping from languages and extensions to loaders.
   Use ``registerBackend<Backend>()`` for an owning result, or supply a
   wrapper to convert a newly loaded system into the configured result type.
   ``registerUnavailable("python", {".lpy"})`` recognises Python models in a
   native-only application and reports that the backend is unavailable.

   .. cpp:function:: Result load(const std::string &filename) const

      Read the file and dispatch using its language header first, then its
      extension. The default result owns a core system. Keep it alive while
      using a reference to the concrete :cpp:class:`lpy::cpp::Lsystem`.
