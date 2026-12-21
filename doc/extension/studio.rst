Adding a backend to Studio
##########################

First add the source loader described in
:ref:`backend-source-loader` and verify derivation outside the editor.
Studio adds a document adapter over the bound engine. The language
identifier must agree in both registries.

Register the loader and the document adapter
============================================

LPy's Python bindings build their source registry in ``modelLoaders()``
in ``src/wrapper/lsystems_wrapper.cpp``. Register the linked backend there
with a wrapper that preserves the concrete engine type, and expose that
type through the bindings. Both ``load_model()`` and
``resolve_model_language()`` use this registry. A private registry in a
standalone C++ application does not extend the registry in the Python
bindings.

Add a ``StudioBackend`` to ``STUDIO_BACKENDS`` in
``src/openalea/lpy/gui/simulation.py`` before constructing an
``LPyWindow``. For example, a backend named ``example`` with a bound
loader and a synchronous Run implementation could register this
descriptor.

.. code-block:: python

    STUDIO_BACKENDS.register(StudioBackend(
        language="example",
        template="%language: example\nAxiom: F(1)\n",
        simulation_type=ExampleSimulation,
        capabilities=frozenset({StudioCapability.RUN}),
        label="Example",
        extension=".lexample",
        editor_mode="cpp",
        encoding="utf-8",
        threaded_run=False,
    ))

This example assumes the loader already recognizes ``example`` and
``.lexample``. Studio uses the descriptor for the New menu and file
filters. Loader registration determines which source goes to that adapter.
The C++ editor mode in the example preserves the raw text and uses C++
highlighting and comment rules. For different editor behavior, extend
the editor's own mode handling.

A valid ``%language`` header takes precedence over the suffix. Studio uses
Python as the fallback when opening older files without a recognized
suffix or explicit header. When resolving an edited buffer before Run or
Save, Studio uses that tab's current backend as the fallback. When
the header is invalid, an available suffix adapter can open the raw
draft without initializing its engine. The
standalone loader keeps strict language resolution. Current Studio and
binding registration takes place during application initialization.
There is no discovery or installation interface for external Studio plugins.

Implement the simulation
========================

Subclass ``AbstractSimulation`` with a constructor accepting
``(window, index, *, backend)``. Own the engine and backend-specific
document state in that instance. Implement source loading and saving,
runtime filename handling, default-document detection and widget state
save and restore. Leave source, caret, tab identity and dirty-state
bookkeeping to the shared adapter where possible. The Python and C++
adapters show how to restore a tab without marking it edited.

Declare only the ``StudioCapability`` entries whose operations the
adapter implements. A Run-only adapter on the existing task path supplies
``updateLsystemCode()``, ``pre_run(task)``, ``run(task)`` and
``post_run(task)``. Pair other advertised actions with their corresponding
callbacks. Use ``setTree()`` to publish a tree and its iteration, and
``viewer_plot()`` on the GUI thread to publish its scene. The
``threaded_run`` flag controls whether Run may use the existing optional
computation thread. Other task callbacks need their own thread-safety
review when the user enables threaded execution.

A compiled adapter can provide a ``compilation_factory(source, filename)``
to use ``StudioCompilation``. Its job implements ``compile()``,
``cancel()``, ``isCurrent(candidate)`` and ``canTrackDependencies()``.
Construct it on the GUI thread from an immutable snapshot. The worker
compiles or checks dependencies while the tab remains editable. Release
the GIL in a blocking native binding and keep the worker free of Qt
widgets and mutable viewer state. Cancellation is a request that can
race the build. The controller discards results for a closed, changed
or superseded document.

The compiled adapter implements ``resumesExecution(action)``,
``prepareExecution(artifact, same_artifact, resume)`` and
``executeAction(action, model, fresh, done, **options)``, plus
``cancelExecution()``. Preparation and publication take place on the
GUI thread. Preparation returns the model, whether it starts fresh,
and options for execution. Call ``done()`` on completion, including
cancellation of a scheduled action, and publish ``simulation.lsystem``
only when its result is ready. Compiling, loading or preparing a successor
can fail while an older result remains visible. Retain all native code
and data needed by any published rule, tree, exported value or scene.
See :doc:`/backend-execution-contract` for ownership examples.

Parameters and integration tests
================================

Choose how a backend describes, applies and persists its parameters.
Studio's ``RUNTIME_PARAMETERS`` capability expects the runtime editor
methods implemented by ``CppSimulation``, including refreshing the
editors and handling scalar and graphical edits. A backend can reuse
the widgets and the ``LsystemParameters`` data model when it supplies
those methods. The C++ JSON companion and the Python initialization
block are backend-specific policies. Persist an owning parameter snapshot
and apply it at the engine's safe boundary. Changes that only update
runtime values should reuse the compiled artifact when applicable.

Test a model both through its bound loader and through the window.
Include header and suffix selection, source save and reopen, action
availability and coexistence with a tab using another backend. For an
asynchronous backend, exercise tab changes, edits, closure and cancellation
while compilation is pending, then verify that a failing reload preserves
the last valid result. The offscreen fixture in
``test/test_studio_backend.py`` intercepts the viewer and can inspect
real PlantGL scenes without an OpenGL window. The
:download:`mixed-tab and adapter tests <../../test/test_studio_multibackend_workflow.py>`
exercise the window and compare saved documents with headless loads.
