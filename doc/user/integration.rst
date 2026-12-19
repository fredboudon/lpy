Integrating L-Py
################

Choose a workflow
=================

* :doc:`python-usage` shows how to load a file, set parameters, inspect
  generations and render a scene from a Python script.
* :doc:`cpp-models` explains compiled rules and callbacks.
* :doc:`cpp-embedding` builds an application that runs a compiled model.
* :doc:`/extension/index` starts a new backend. For the individual
  interfaces, see :doc:`/extension/adapters`.

.. _selecting_model_language:

Selecting the model language
============================

Use ``load_model(path)`` to select the backend from a file.

.. code-block:: python

    from openalea.lpy import load_model

    system = load_model("myfile.lpy")

A file can declare its language on a line of its own before any model code
and after the optional LPy version tag.

.. code-block:: text

    %language: cpp
    Axiom: F(2)

The supported identifiers are ``python`` and ``cpp``. An explicit
declaration takes precedence over the extension. Without a declaration,
``.lpy`` selects Python and ``.lcpp`` selects C++. ``load_model()`` returns
an instance of the selected class. The explicit ``Lsystem`` and
``LsystemCpp`` classes keep their backend and report a language conflict
before changing the current model. A malformed or repeated declaration
reports its line number. The declaration occupies one source line so that
later diagnostics keep the original numbering.

An editor can call ``resolve_model_language(source, filename)`` on a source
buffer to obtain the language identifier without loading the model. The
filename supplies the extension and the diagnostic path. An optional
``fallback`` supplies a registered language for buffers with neither a
declaration nor a recognized extension.

.. _cpp_parameter_companion:

C++ parameter files
===================

Studio uses a companion file named after the complete source filename. For
``forest.lcpp``, use ``forest.lcpp.json`` in the same directory. The mechanism also
works for C++ models whose language header overrides their filename extension.

Run or rewind the model to populate Studio's scalar table. You can edit the
values after a successful load. Names and types come from the C++ declarations.
The JSON categories group the rows, and numeric bounds constrain edits. The
category's ``enabled`` field is preserved as presentation metadata. The
companion uses the existing L-Py JSON schema for scalars. It accepts boolean,
integer, finite real and text values. Use decimal or exponent notation such as
``2.0`` for a real parameter.

Here is a companion for a C++ model declaring
``LPY_PARAMETER(double, growth, 1.5);``.

.. code-block:: json

    {
      "schema": "lpy",
      "version": "1.0",
      "parameters": [
        {
          "name": "Growth",
          "enabled": true,
          "items": [],
          "scalars": [
            {"name": "growth", "type": "Float", "value": 2.0,
             "min": 0.1, "max": 10.0, "precision": 3}
          ]
        }
      ]
    }

A widget edit updates the live engine and subsequent derivations. To apply a
changed value to load-time expressions such as the axiom, use Run or Rewind.
Save writes the explicit scalar values and their categories and leaves
omitted values to the C++ defaults. Save As copies the companion under the
new source name. If the companion changes externally, the next simulation
command loads its values with a fresh engine. If there are unsaved scalar
edits, Studio reports the conflict so you can keep a copy of the external
file or reload the document. An invalid companion reports its path and
reason. The source remains editable and Studio keeps the last valid result.

Use the same companion outside Studio with the Python helper below. It applies
the overrides before the engine builds its axiom and rules. Pass
``parameters=None`` to use the model defaults, or supply an explicit
``LsystemParameters`` object. The standard ``load_model()`` and
``LsystemCpp(path)`` entry points use the model declarations directly.

.. code-block:: python

    from openalea.lpy.lsysparameters.native import load_cpp_model

    system = load_cpp_model("forest.lcpp")
    print(system.runtimeParameterValues())
    tree = system.derive()

Parallel C++ production
=======================

A C++ system defaults to one production thread. Set
``system.setProductionThreadCount(4)`` in C++ or
``system.productionThreadCount = 4`` on ``LsystemCpp`` in Python to allow
up to four workers. Opt a loaded production rule in with
``system.setProductionRuleParallelizable(index, group)``. For rules created
in C++, call ``rule.setParallelizable(true)`` before adding the rule.

The opt-in requires independent rule bodies. A rule may use ``nproduce``
and return a production, with the same ordering as in sequential derivation.
Concurrent bodies must avoid order-dependent effects and mutation of shared
model state. The first implementation parallelizes single-symbol,
context-free productions. A step uses the sequential path if an active rule
is ineligible, the input contains a cut or foreign parameters, the context
already has a pending production, or a debugger is attached. Rules backed
by a Python callback are always sequential.

On Python ``Lsystem``, the historical ``Multicore parallel rewriting``
context option now requests the core scheduler. A step that uses the
Python matcher or Python rule bodies falls back to sequential production
on the calling thread, with its GIL held. For parallel execution of native
models from Python, use ``LsystemCpp`` and opt in the compiled rules as
shown above.
