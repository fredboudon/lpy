Extension Guide
===============

A backend translates its language into rules the shared engine can run.
Read the execution contract for required interfaces, then build the small
standalone consumer and change one rule at a time.

See :doc:`/api/cpp/core` for the public tree and registry interfaces.

.. toctree::
   :maxdepth: 1

   /backend-execution-contract
   /user/minimal_backend
   adapters
   studio

Checking backend parity
-----------------------

The :download:`common lifecycle test <../../test/test_backend_contract.py>`
runs the same model through ``Lsystem`` and ``LsystemCpp``. The host-specific
hooks stop the first derivation and publish an empty scene. The test resumes
the derivation after a failed reload, checks that the loader kept the scene
and iteration, and verifies that rendering leaves turtle queries untouched
until they are explicitly applied. It also checks that a successful reload
can replace the model with an axiom alone and that execution restores the
caller's context.

Run the parity test against a build with the Python bindings available.
The matching regressions in ``test/test_cpp_bindings.py`` cover variadic
captures with a partial C++ frame, Python pack container compatibility, and
nested repetitions and alternatives. ``test/test_tree_matching.py`` checks
the axial matching modes.
The hook regressions in ``test/test_native_interpretation_hooks.py`` check
the order and rendered effect of commands returned by C++ interpretation
hooks with and without interpretation rules.
The turtle regressions in ``test/test_cpp_bindings.py`` also exercise mixed
parameter layouts, a Python list updated in place by ``GetPos``, and C++
typed fields preserved when ``GetFrame`` fills a partial declaration.

.. code-block:: bash

   python -m pytest -q test/test_backend_contract.py test/test_cpp_bindings.py \
     test/test_tree_matching.py test/test_native_interpretation_hooks.py
