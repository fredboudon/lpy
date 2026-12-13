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
