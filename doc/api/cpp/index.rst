C++ API
========

Choose the interface that matches where your code runs.

* Backend authors link ``LPy::core``. Start with :doc:`/user/minimal_backend`.
* A native application links ``LPy::cpp``. See :doc:`/user/cpp-embedding`.
* A compiled model uses ``<lpy/model/model.h>``. See :doc:`/user/cpp-models`.

.. toctree::
   :maxdepth: 1

   core
   native
   model

These pages select public declarations from the SDK. See the
:doc:`/backend-execution-contract` for template requirements and
:doc:`/developer/data-and-lifetimes` for ownership.
