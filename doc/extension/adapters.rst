Backend adapters
################

A typed backend derives from
``lpy::core::SystemExecution<Backend, Rule, ModuleArguments>``.
The system provides the public execution, interpretation, animation and
recording interfaces. Start with :ref:`rules in memory <backend-in-memory-rules>`
to verify module creation, matching and production before adding a source
loader. Hook dispatch, viewer callbacks and parallel rule execution are
optional capabilities.

* Supply ``backendContext() const`` returning a reference to the system's
  context. ``LsysContextWithProduction`` provides the usual ``nproduce``
  buffer. Derive a context from it when the language needs callbacks or
  additional state. Override ``resetBackendState`` for state reset before
  declarations are cleared, and ``clearBackendResources`` for cleanup after
  the declarations and production have been cleared. The core supplies the
  execution and matching options. A context that defers registration can
  call ``addMatchingOptions()`` when it builds its option table.
* For rule captures, supply a
  :ref:`backend matching adapter <backend-matching-adapter>`.
* To use the standard turtle commands, supply a
  :ref:`backend turtle adapter <backend-turtle-adapter>`.
* To expose ``read()`` and ``setCode()``, supply a
  :ref:`source loader <backend-source-loader>`.
* To expose ``InLeftContext`` and ``InRightContext`` to rule bodies, use the
  :ref:`context query adapter <backend-context-queries>`.
* To expose callbacks to the host language, implement the
  :ref:`model hook adapter <backend-model-hooks>`.

The built-in selection handling is available through
``context.requestSelection(message)`` and
``context.setSelectionAlwaysRequired(enabled)``. A compiled C++ hook can
request selection with ``event.requestSelection(message)``. The selected
indices become ``X`` modules before the next production step. The optional
viewer adapter can be installed with the selection functions in
``core/render/plot.h``.

.. _backend-in-memory-rules:

Defining rules in memory
~~~~~~~~~~~~~~~~~~~~~~~~

Use ``lpy::core::MatchingRule<RuleBackend>`` for rules with language-specific
parameters. For a new rule backend, ``RuleBackend`` can declare just the
``Matching`` type. The rule derives the pattern, arguments, iterator map
and filter types from the matching engine. The engine appends captures
through its matching adapter. A rule backend can supply ``append_captures()``
when it needs its own capture assembly.

.. code-block:: cpp

    struct RuleBackend {
        using Matching = lpy::core::MatchingEngine<MatchingValues>;
    };

In the rule subclass, set the predecessor and call
``collectFormalParameters()``. Implement ``clone()`` and
``execute(const Arguments*)``. Call ``executeProduction()`` around the
language body. The shared executor places emissions from ``nproduce``
before the body's returned modules. When there are no pending emissions,
an empty optional declines the rule and an explicit empty tree applies an
empty production.

Use ``setAxiom()`` and ``addRule()`` to run a model assembled in memory.
``makeModule()`` uses the backend's ``makeBackendModule(name, values)`` to
materialize its parameter storage. See
:ref:`the matching adapter <backend-matching-adapter>` for pattern and capture
storage.

.. _backend-source-loader:

Loading source models
~~~~~~~~~~~~~~~~~~~~~

Supply ``reloadModel(source, filename)`` to implement the shared ``read()``
and ``setCode()`` entry points. The front end parses the source and implements
the evaluation and rule-body compilation needed by its host language.
``lpy::core::LsystemBuilder<Rule>`` assembles the parsed model and retains
its filters through the core's owning ``ConsiderFilterPtr``.
Both backends implement their ``Lsystem::SourceBuilder`` in
``source_builder.cpp`` and generate host code in ``codegen/source_generator.cpp``.

Use ``lpy::core::ModelLoaderRegistry`` when the source selects its backend.
Register the backends linked into the host. A native SDK application can
register C++ alone.

.. code-block:: cpp

    #include <lpy/core/model_loader.h>
    #include <lpy/cpp/lsystem.h>

    lpy::core::ModelLoaderRegistry<> loaders;
    loaders.registerBackend<lpy::cpp::Lsystem>();
    loaders.registerUnavailable("python", {".lpy"});
    auto model = loaders.load("myfile.lcpp");

A new backend supplies its ``modelLanguage`` identifier and
``loadModelSource(source, filename)``. Supply ``modelExtensions`` for suffix
dispatch. Explicit language headers take precedence. Reserve a known but
unlinked backend with ``registerUnavailable`` to distinguish it from an unknown
language. The registry reads the file once
and passes its source and original name to the selected backend. Bindings
can specify their own result type and provide a wrapper when registering
a backend to preserve the concrete host object.

Choose the builder path according to when the language binds modules.

* ``build(tree, backend)`` walks the syntax tree in source order, compiles
  the model after the visit and reads the axiom. An interpreted loader can
  construct an ``ActiveModuleDeclarations`` from its context and expose it by
  reference through ``moduleDeclarations()``.
* ``buildStaged(tree, backend)`` calls ``prepare(tree, plan)``, applies
  declarations and filters in source order, then assembles the axiom,
  numeric settings, groups and rules. A compiled loader can construct a
  ``StagedModuleDeclarations`` from its ``SourceModuleClasses``, expose it by
  reference through ``moduleDeclarations()`` and publish its declarations when
  the new model is ready.

The declaration adapters are in ``lpy/core/sourcemoduledeclarations.h``.
They manage module names, aliases, scales and inheritance. The source loader
converts filter operands to module classes through ``resolveFilter(node)``,
using its own syntax. The builder assembles the filter and attaches it to
the rules in the corresponding section. Derive the source builder from
``LsystemBuildNotifications`` for defaults for ``modulesAdded()``,
``filterResolved()``, ``ruleAdded()`` and ``finish()``. The staged path
also offers ``finishBindings()`` before it reads the axiom.

Use ``reloadPreparedModel(filename, prepare, publish)`` for a staged load.
The core checks rule compatibility before it calls ``publish`` to install
the new context and resources. Finish fallible preparation before that
callback installs the backend state. ``StagedModuleDeclarations::publish(context)``
installs declarations, aliases and their metadata in the context.

Use ``reloadWorkingModel(filename, load, restoreNamespace, restoreResources)``
when the language evaluates code in the live system. On failure, the core
restores the derivation and declarations, calls ``restoreNamespace``,
restores the execution settings, production buffer and cached scene, then
calls ``restoreResources``. A loader can override
``restoreModelAfterLoadError()`` to preserve its language's exception state
during rollback.

.. _backend-context-queries:

Querying the context of a rule match
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

``MatchingRule::currentQuery()`` gives a rule body access to its active
``ContextQuery<Matching>``. To implement the host's context functions, lower
the query to a pattern and call ``match(left, pattern)`` for a boolean result
or ``capture(left, pattern, receive)`` to receive named captures. Pass
``true`` for ``InLeftContext`` and ``false`` for ``InRightContext``.
The core runs the match and advances that side's cursor on success. The
capture form forwards each named value to ``receive`` for conversion into
the host's capture container. A failed query leaves its cursor in place.

Use ``executeProductionWithQuery(body, context, query)`` when the host
functions take their query implicitly. It supplies a
``ContextQueryScope<Query>`` for the rule body, including a null binding for
an inner call without a query. The query belongs to the active match and its
lifetime ends with that match.

.. _backend-model-hooks:

Adapting model hooks
~~~~~~~~~~~~~~~~~~~~

Implement ``invokeHook(const HookEvent&)`` on the context to call the host
language. ``HookEvent`` identifies the phase and provides the input tree, an
editable tree when available, the turtle for interpretation, and a lazy
scene provider for ``EndEach`` and ``End``.

For derivation hooks, use ``HookResult::scene`` to publish a replacement.
An explicit null replacement invalidates the cached scene. With no
replacement, the existing scene is preserved and an input snapshot is
available as a fallback. Request ``Original`` or ``Current`` to render a
copy from before or during the hook. Request ``Working`` to render the
editable tree and keep turtle query updates such as ``GetPos`` in it.
``Original`` and ``Working`` honor the frame-display flag.

For interpretation hooks, translate any returned commands into
``HookResult::commands``. The core runs commands from
``StartInterpretation`` before it traverses the model and commands from
``EndInterpretation`` afterward. The returned sequence goes directly to the
turtle, so interpretation rules apply only to the model's tree. See
:ref:`C++ hook returns <cpp-interpretation-hook-returns>` for a model example.

.. _backend-matching-adapter:

Adapting pattern matching
~~~~~~~~~~~~~~~~~~~~~~~~~

For fixed-arity patterns, use ``PatternModule<AbstractParamModule<PatternVariable>>``
in a ``PatternString``. The built-in pattern variable handles named and
ignored captures. Derive a matching adapter from
``lpy::core::MatchingBackendDefaults<Pattern, Captures>`` and instantiate
``lpy::core::MatchingEngine`` with the adapter. The defaults supply the type
aliases, sequence operations for adding captures and predicates for the
built-in pattern variables. ``ModuleArgumentReader<ParameterList>`` reads
arguments from modules that use the backend's layout. The minimal adapter
adds ``name_value()`` to represent a captured module name.

A backend can override ``argument_at()`` to read foreign layouts and supply
its own condition checks and value conversions. For a backend that stores
nested patterns and captured module classes, supply the optional access type
to ``PatternModule``.

Both backends expose their ``PatternString`` through ``patternstring.h``.
Python's ``LsysVar`` carries a capture name and optional Python value or
predicate. C++'s ``PatternArgument`` is a tagged value that can also hold
a literal, a nested pattern or a module class.

The default advanced capture operations report a ``std::logic_error`` naming
the feature when a match needs it. A backend can support fixed-arity patterns
with named captures without implementing packs, subpatterns, repetitions or
module and iterator captures.

To support variadic captures, provide ``pack_positional(Arguments&&, bool)``,
``make_keyword_pack()`` and ``set_keyword(pack, name, value)``. The core
determines which arguments belong in each pack and keeps their order.
It handles named fields at the start of a C++ module's arguments, for example
when ``GetFrame`` appends vectors after a partial typed declaration. The backend
chooses the representation of each pack. With the default Python collector,
the boolean argument preserves the historical ``ArgList`` for a sole
positional pack in the constrained or wildcard forms.

For repetitions, supply ``capture_count(const Arguments&)`` and
``capture_at(const Arguments&, index)`` to give the core access to the
captures from each match. The core groups the values for each variable in
tree order and wraps each group with ``pack_positional(..., false)``.
Existing adapters can use the earlier pack hooks and ``fusion_args()``.

Both backends define their ``detail::MatchingBackend`` in
``matching_backend.h``. In C++, ``matching.h`` exposes the
``MatchingEngine`` alias.
``matching.cpp`` implements the exported ``MatchingEngine`` facade.
``matching_compat.cpp`` implements the historical ``MatchingImplementation``
entry points. The Python capture collector implementations live in
``argcollector_impl.h``.

The Python helpers that parse, convert and format the core's ``AxialTree``
live in ``axialtree_io.h`` and ``axialtree_io.cpp``. The historical Python
includes ``argcollector_core.h`` and ``axialtree.h`` still work.

.. _backend-turtle-adapter:

Adapting turtle arguments
~~~~~~~~~~~~~~~~~~~~~~~~~

Call ``lpy::core::render::initializeModuleClasses()`` before creating modules.
Implement a ``TurtleArguments`` view over a writable ``ParamModule`` and
provide an adapter through the backend's ``turtleFallbackAdapter()`` method.
``SystemExecution`` builds the standard command interpreter from that
adapter. Reuse the same adapter for the backend's layout and its fallback.

.. code-block:: cpp

    const lpy::core::render::TurtleAdapter& turtleFallbackAdapter() const {
        return turtleAdapter;
    }

Construct ``turtleAdapter`` with ``TurtleAdapter::fromArguments<MyTurtleArguments>()``
and register its address in ``ArgumentPresentation<ParameterList>::turtle``.
Modules with this layout use their own adapter in any interpreter.
The fallback supplies the backend's representation for a module without an
adapter, such as a bare ``GetPos()`` without argument storage. A backend
with a typed module wrapper can pass the wrapper as the second template
argument to ``fromArguments()``. The adapter copies the wrapper back into
the tree after the command succeeds.

Implement ``size()`` to expose the argument count and ``readObject()`` to
convert fields to the requested C++ or PlantGL types. For an overload probe,
report whether the field can be read as the requested type. For a required
read, set the supplied value and indicate success. The core checks field
positions and reports missing arguments or failed reads through the error
handler. The backend supplies its language's conversions and any conversion
exceptions. The default ``isNone()`` returns ``false``. Override it for a
backend with a null argument.

The default diagnostics write warnings to ``std::clog`` and throw
``std::invalid_argument`` for errors. A backend can override
``TurtleArguments::warning()`` and ``TurtleArguments::error()`` to route command
diagnostics, and provide ``turtleErrorHandler()`` for interpreter errors such
as unmatched brackets.

For query results, implement only the writes supported by the backend.
The standard query helpers choose the fields to update and call the
corresponding operation.

* ``appendQueryVector(const Vector3&)`` appends one vector for a query with
  no arguments or a missing component of ``GetFrame``.
* ``tryWriteQueryVector(index, const Vector3&)`` updates a single vector
  destination. Return ``false`` for a scalar destination so that the common
  code can write the first coordinate through ``writeQueryScalar()``.
* ``writeQueryScalar(index, real_t)`` updates an existing coordinate slot.
* ``replaceQueryVector(index, const Vector3&)`` updates an existing frame
  field in the backend's parameter representation.

The default writes report an error if the requested operation is unsupported.
A backend can override ``setVector()`` and ``setFrame()`` when it needs to
dispatch queries through its own module API.

Recompile external backends that subclass ``TurtleArguments`` against this
version of the SDK because its virtual interface has changed.

Override ``interpretationTurtle()`` or ``productionQueryTurtle()`` to supply
a persistent turtle. Implement ``prepareInterpretationRuleArguments(PGL::Turtle&)``
to adapt the rule arguments to the live turtle. The overload without a
turtle is used by ``applyInterpretationRules()``. A stepped interpreter
uses the same traversal through ``runInterpretation()`` and handles frame
display and interruption through its interpreter callbacks.
