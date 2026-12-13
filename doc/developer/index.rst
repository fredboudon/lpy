Developer Guide
===============

Follow a model from its source file to a scene. The core stores modules,
matches rules and coordinates derivation. A backend gives meaning to host
expressions, arguments and callbacks. The bindings expose these services
to applications.

To implement a new language, start with the :doc:`/extension/index`.
For a public entry point, see the :doc:`/api/index`.

.. toctree::
   :maxdepth: 1

   architecture
   data-and-lifetimes
   parsing-and-loading
   execution-and-rendering
   documentation

Compare :cpp:class:`lpy::core::AxialTree` with its Python binding
:py:class:`openalea.lpy.AxialTree`. For native model callbacks, see
:cpp:struct:`lpy::model::DerivationEvent`.
