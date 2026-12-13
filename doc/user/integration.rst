L-Py in scripts or in third party applications
###############################################

Manipulation of Lsystems
=====================================

Using the openlea.lpy module, Lsystems can be manipulated directly using the 'Lsystem' object. Main actions are the creation and the derivation of an Lsystem.

Creation
--------

To create an Lsystem, a file or a string containing the code can be used.

.. code-block:: python

    from openalea.lpy import *

    l = Lsystem("myfile.lpy")

or 

.. code-block:: python

    l = Lsystem()
    l.setCode(mycode)

Both backends accept a model containing just an axiom, for example
``Axiom: F``. If loading via ``read`` or ``setCode`` fails, the previously
loaded model remains available.

.. _selecting_model_language:

Selecting the model language
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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

To configure the creation of an Lsystems by setting predefined variables, it is possible to pass as an argument a dictionnary of variables.

.. code-block:: python

    variables = {'VAR1' : VALUE1 , ... }
    l = Lsystem("myfile.lpy", variables)

In such case, the variables contained in the dictionnary may overwrite graphically defined variables if they have similar names or variable in the model defined using the ``extern`` command. 

The ``extern`` command can be used to set variables that are defined with default value in the Lsystem but can be redefined externally. For instance, in the following example, the ``VAR1`` is redefined externally.

.. code-block:: python

    # myfile.lpy
    extern(VAR1 = VALUE1)
    Axiom: F(VAR1)

.. code-block:: python
    
    # application of the lsystem
    l = Lsystem("myfile.lpy", {'VAR1' : VALUE2})

Derivation
----------

The standard way to apply derivation on an Lstring using a Lsystem is to use the function ``derive``. Its parameters are the lstring on which derivation is applied, the iteration number to which the derivation corresponds and the number of iterations to apply. Default values for lstring, iteration number and number of iterations are the axiom, 0 and derivation length respectivelly. An extra optimization parameter makes it possible to indicates if the lstring has already been used for interpretation (and thus environmental modules are completed). 

Thus an Lsystem can be simulated with the following code


.. code-block:: python

    l = Lsystem("myfile.lpy")
    lstring = l.derive()

To have all intermediate lstrings, the following code can be used

.. code-block:: python

    l = Lsystem("myfile.lpy")
    lstring = l.axiom
    for i in range(l.derivationLength):
        lstring = l.derive(lstring, i, 1)

A more compact version using iterator is 

.. code-block:: python

    lsystem = Lsystem("myfile.lpy")
    for lstring in lsystem:
        pass

Both ``Lsystem`` and ``LsystemCpp`` support ``derivations()``, which yields
the axiom (step zero) and then each intermediate tree up to the configured
derivation length. Use ``derivations(stop)`` to set the last step, or
``derivations(start, stop, step)`` to choose the first step and the interval
between trees. The stop is included when the interval reaches it exactly.

To resume from an existing tree in either Python class, call
``system.derive(tree, starting_iter, nb_iter)``. The same overload is
available on ``lpy::cpp::Lsystem`` in C++. For example,
``system.derive(tree, 2, 1)`` takes the tree after two steps and runs step
three.

Both backends use the same derivation lifecycle:

* ``Start`` runs when the starting iteration is zero. It sees iteration 1
  and can stop the run before the first step.
* ``StartEach`` and ``EndEach`` see the one-based number of the step
  being executed. Group and direction changes made in ``StartEach`` apply
  to that step. A stop requested during the step takes effect after
  ``EndEach``.
* ``End`` runs when the derivation reaches the configured derivation length,
  including a stop requested during that final step. For a partial run,
  resume with the returned tree and the last completed iteration.
* A nonempty axiom with no rules can still run the step hooks.
  ``returnIfNoMatching`` is off by default. When enabled on the context,
  the loop stops after the first step without a match. If there are no
  rules or the input is empty, the step loop is skipped. A request ending
  at the configured derivation length still runs ``End`` on that fast path.

When embedding LPy in a C++ application, ``lpy::python::Lsystem`` and
``lpy::cpp::Lsystem`` share the entry points ``read(filename)``,
``setCode(source)``, ``derive``, ``decompose`` and ``partial_derivation``.
Use ``executionContext()`` to access the common context for operations such
as selecting a rule group or changing direction. The typed ``context()``
accessors are also available.

Execution state and matching
----------------------------

``SystemExecution`` exposes ``isRunning()`` on both hosts. The shared execution
guard covers derivation, decomposition, rendering, animation, recording and
model replacement. It rejects a second guarded operation on the same
system while the first is running, including a call from one of its hooks.
The guard is released on return or on exception. Hooks that receive a scene
provider can use it during the current operation.

Use ``executionContext()`` in C++ to access the common context API regardless
of the backend. In Python, use ``context()``. A call to ``stop()`` on this
context requests termination at the next stop check. In Python, the legacy
``forceRelease()`` method now makes that same request during execution. It
keeps the guard held until the operation exits.

``Module matching``, ``Module inheritance`` and ``String matching`` belong to
the context. ``options.setSelection(...)`` stores a choice for the next
activation. ``options.activate(...)``, ``options.activateSelection(...)``
and ``activateOptions()`` apply the relevant selections immediately when
that context is current. Leaving a nested context restores the outer
context's applied settings, including when a callback raises. An explicit
choice takes precedence over the matching engine's static fallback, even
when it equals the option's original default. The fallback setters remain
available to callers of the matching engine.

The active context and module registry are shared across the process.
Schedule overlapping operations on different systems from different
threads externally. Native parallel production inside a single operation
uses the active settings for both the rule index and its workers.

Implementing a backend
----------------------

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

Parallel C++ production
-----------------------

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

Axiom and rule groups
---------------------

Assign ``system.axiom`` in Python or call ``system.setAxiom(tree)`` in C++.
Both backends honor the context's axiom decomposition option. When enabled,
assignment applies decomposition with the current group, its group-zero
fallback and the system's decomposition depth.

Use ``target.addRulesFrom(source)`` to copy production, decomposition and
interpretation rules by group. The receiver keeps its axiom, depths, context
and derivation length. ``addSubLsystem(source)`` is an alias for this
operation in both backends. In the C++ API, ``addRulesFrom`` accepts the
common ``lpy::core::Lsystem`` type.

In the Python backend, use ``target.importSubLsystem(source)`` to copy rules
and import the source context, including its namespace and module
declarations. This is the replacement for C++ callers that previously used
``lpy::python::Lsystem::addSubLsystem`` to import the context. The
``lpyimport`` directive in Python models keeps its context-import behavior.


Explicit interpretation steps
-----------------------------

The same methods are available on both backends in Python and C++.

* ``applyInterpretationRules(tree)`` returns the rewritten chain for the
  selected group and interpretation depth. It skips interpretation hooks and
  does not execute turtle commands in the chain. Python rule bodies that take
  a turtle receive a fresh turtle.
* ``applyTurtleQueries(commands)`` executes the turtle commands in order and
  writes query results such as ``GetPos`` into the supplied tree.
* ``renderScene(commands)`` builds a PlantGL scene from an already interpreted
  chain of commands. It executes commands on a copy. A mutable Python object
  shared with the source tree can still be updated in place if it was passed
  as the query target.

.. code-block:: python

    commands = system.applyInterpretationRules(system.derive())
    system.applyTurtleQueries(commands)  # Keep query results for later use.
    scene = system.renderScene(commands)

The query pass is optional when you only need the scene. The explicit command
passes skip interpretation rules and hooks.

``GetPos()`` fills one argument with a vector on both backends. Python
callers read a PlantGL ``Vector3``. C++ rules can capture it with
``GetPos(p)`` and read it with ``p.as<std::array<double, 3>>()``.
Use ``GetPos(0, 0, 0)`` in a C++ model that captures three scalar
arguments with ``GetPos(x, y, z)``. Existing coordinate slots are filled up
to the third, and an existing writable vector is updated as one field.
Python mutable sequences supplied as the sole argument are updated in place.
The same layout applies to ``GetHead``, ``GetUp``, ``GetLeft`` and ``GetRight``.

``GetFrame()`` fills four vectors in position, heading, up and left order.
The query replaces existing dynamic arguments, appends the missing vectors
and leaves any arguments after the fourth intact. In a C++ model, existing
typed vector fields keep their type and are updated through their coordinate
setter. If a typed declaration provides fewer than four fields, the new
vectors are appended alongside those fields and the declared names continue
to refer to the original fields.

In both backends, ``derive()`` interprets the working tree before a production
step whose selected rules match a turtle query such as ``GetPos``. The
interpretation rules and hooks run before the production captures read the
query values. When resuming with a tree whose queries have already been
filled, pass ``previouslyinterpreted=True`` to reuse its values for the first
step.

Use ``sceneInterpretation(tree)`` for the integrated traversal with a live
turtle and interpretation hooks. It renders a working copy on both
backends. ``plot(tree)`` uses the same rendering behavior and then runs
``PostDraw``. Use ``interpret(tree)`` to run the integrated traversal and
return the resulting commands. It writes query results into any source
modules traversed directly when given a mutable tree, including an
``AxialTree`` in Python. Its C++ overload for a const tree works on a copy.

For Python callers who previously relied on ``sceneInterpretation`` or
``plot`` to fill queries in the source, use ``interpret(tree)`` for the
integrated traversal or ``applyTurtleQueries(commands)`` for a tree that
already consists of commands. Native callers who previously used
``interpret`` for rule application alone can call
``applyInterpretationRules``.

Graphical output
----------------

A visual interpretation can be made using a 3D turtle. For this the function ``turtle_interpretation`` of the Lsystem can be used. Custom turtle deriving from PlantGL ``Turtle`` class can be defined and used. By default, a ``PglTurtle`` is used which output PlantGL primitives. 
A computation of the PlantGL representation at each step can thus be defined in the following way:

.. code-block:: python

    from openalea.lpy import *
    from openalea.plantgl.all import *

    lsystem = Lsystem("myfile.lpy")
    for lstring in lsystem:
        t = PglTurtle()
        lsystem.turtle_interpretation(lstring, t)
        scene = t.getScene()


Note that an interpretation of the lstring as a PlantGL scene can be computed directly with the ``sceneInterpretation`` of the Lsystem object.

.. code-block:: python

    from openalea.lpy import *

    lsystem = Lsystem("myfile.lpy")
    for lstring in lsystem:
        scene = lsystem.sceneInterpretation(lstring)


Plotting directly the 3D scene from the Lstring is also possible with the function ``plot`` of the Lsystem object. 

.. code-block:: python

    from openalea.lpy import *

    lsystem = Lsystem("myfile.lpy")
    for lstring in lsystem:
        lsystem.plot(lstring)


In such case, the viewer used to plot the 3D scene can be parameterized (By default it is the PlantGLViewer). For this the function ``registerPlotter`` of the lpy module can be used. It allows to register a plotter whose following interface are expected

.. code-block:: python

        class Plotter:
           def __init__(self): 
                pass
           def plot(self,scene): 
                pass
           def save(self, fname, format): 
                """ Save the view of the 3D scene in fname with the given format (PNG, JPG) """
                pass
           def selection(self): 
                """Should return a list of id of selected elements """
                pass
           def waitSelection(self, txt): 
                """ Wait for selection of elements with the following text """
                pass

Both backends provide ``animate()`` and ``record()`` in Python and C++.
They display the initial tree and step through the derivation with the
registered plotter. ``animate(dt)`` paces the display and returns the last
tree. ``record(prefix)`` writes a numbered image for the initial tree and
each step. When a step skips refresh, the saved image shows the previous
view. A stop request during a step takes effect after processing its image.
When a frame is rendered from the working tree, turtle queries such as
``GetPos`` update that tree for the next iteration. A hidden frame or a
frame drawn from a cached scene skips this interpretation and keeps the
query values present in the tree after the step.

.. _compiled_cpp_models:

Running a C++ model from Python
-------------------------------

The :download:`branching example <../../share/examples/lcpp/branching.py>`
loads :download:`branching.lcpp <../../share/examples/lcpp/branching.lcpp>`
with ``LsystemCpp``. Keep both files in the same directory. LPy uses a C++17
compiler to compile the rule bodies when it loads the model. The script runs
the production rules, then uses ``LsystemCpp.sceneInterpretation()`` to apply
the interpretation rules and render the turtle commands directly in PlantGL.
Calling ``system.plot(tree)`` sends that scene to the registered LPy plotter.
For an already interpreted tree, ``generateScene(tree)`` and ``plot(tree)``
read each module's own parameter storage, including mixed Python and C++ trees.
Both backends return an ``AxialTree``. Indexing and iteration give writable
``ParamModule`` objects. For example, ``tree[0][0] = 2`` updates the first
argument in the tree. Copies have independent values. After a structural
edit, previously obtained modules and iterators keep their original storage.
Use ``system.makeModule(name, *values)`` to create a module
with the storage and declarations of that system. For example, given the
C++ declaration ``module Segment(double length)``,
``system.makeModule("Segment", 2).getParameter("length")`` returns ``2.0``.
The Python backend accepts arbitrary Python objects. For C++ models, the
factory accepts numeric, boolean, string and PlantGL ``Vector3`` arguments.
Fields of model-defined C++ types can be constructed inside the model.
A typed declaration such as ``module A(double length, Position pos, double diameter)``
stores the three values in a generated C++ structure. A rule can read a
model-defined field with ``const Position& p = pos.as<Position>();``. The tree
keeps the compiled model alive for as long as it needs the stored fields.
L-Py preserves these types through the axiom, captures and the
``produce``, ``nproduce`` and ``makestring`` commands. For example,
``produce Segment(x)`` forwards a capture with its original type. Use
``x.as<std::int64_t>()``, ``x.as<std::uint64_t>()``, ``x.as<bool>()``
or ``x.text()`` when a rule needs the exact value. Numeric captures can
also convert to ``double`` for arithmetic or functions that take a
``double``. For templates that deduce their argument types, specify the
type explicitly when mixing captures with numeric literals, for example
``std::max<double>(x, 0.0)``.

To use a model-defined position with turtle commands such as ``MoveTo``,
define a coordinate conversion in the same C++ namespace as the type.
The getter returns a two- or three-element ``std::array<double, N>``.
Provide a setter when a turtle query such as ``GetPos`` or ``GetFrame`` should
write the field.

.. code-block:: cpp

    struct Position { double x, y, z; };
    std::array<double, 3> lpy_turtle_coordinates(const Position& p) {
        return {p.x, p.y, p.z};
    }
    void lpy_set_turtle_coordinates(Position& p, const std::array<double, 3>& coords) {
        p = {coords[0], coords[1], coords[2]};
    }

.. code-block:: shell

    python share/examples/lcpp/branching.py

Pass ``--no-viewer`` to build the scene without opening a window.

Embedding the native runtime in C++
-----------------------------------

Configure LPy with ``-DLPY_BUILD_PYTHON=OFF`` for a native installation.
Consumer projects can use its installed CMake package.

.. code-block:: cmake

    find_package(LPy CONFIG REQUIRED)
    add_executable(my_model main.cpp)
    target_link_libraries(my_model PRIVATE LPy::cpp)

Add the LPy installation prefix to the consumer's ``CMAKE_PREFIX_PATH``
if it is not already on CMake's search path. The
:download:`minimal example <../../share/examples/lcpp/embed/main.cpp>` uses
``<lpy/core/model_loader.h>`` and ``<lpy/cpp/lsystem.h>`` to load and derive
a :download:`model with an explicit C++ header <../../share/examples/lcpp/embed/model.lpy>`.
The example uses a ``.lpy`` filename to show that the header determines the
backend.

Minimal backend using the core SDK
----------------------------------

The :download:`minimal backend <../../test/core/minimal_backend/main.cpp>`
and its :download:`CMake project <../../test/core/minimal_backend/CMakeLists.txt>`
use only ``LPy::core`` from an installed LPy package. From the repository root,
build and run the example after installing LPy with ``LPY_BUILD_PYTHON=OFF``.
Set ``CMAKE_PREFIX_PATH`` to the LPy prefix and any dependency prefixes needed
to locate PlantGL, Qt and Boost.

.. code-block:: sh

    cmake -S test/core/minimal_backend -B build-minimal-backend \
      -DCMAKE_PREFIX_PATH="/path/to/lpy;/path/to/dependencies"
    cmake --build build-minimal-backend --config Release
    ctest --test-dir build-minimal-backend -C Release --output-on-failure

The example defines its own rule type with ``MatchingRule``, a
``MatchingBackendDefaults`` adapter for fixed-arity patterns, a context based
on ``LsysContextWithProduction``, and a typed argument view for the core
turtle. The matching checks cover named and ignored fields, and the default
diagnostics for a positional pack and an alternative subpattern.
The view implements conversion and field writes, and the system supplies
``turtleFallbackAdapter()`` to the common interpreter.
Follow :doc:`minimal_backend` to load models from the fixture directory.
Keep ``parameters.lmin``, ``parameters.lcpp`` and ``malformed.lcpp`` alongside
the CMake project. CTest passes that directory to the executable.

The example also constructs an axiom and rules in memory. It checks that ``nproduce``
emits a parameterized marker before the explicit production, that the
interpretation rule preserves an integer argument, and that the core uses
``F`` to create a PlantGL scene and ``GetPos`` to write either a vector or
three existing integer fields in the command tree. It checks that ``GetFrame``
keeps trailing arguments. A read-only view draws with a zero-argument ``F``
and reports an error for queries that require writes. The system reports an
active derivation inside the rule and restores the caller's context when it
returns.

The example stores integers, strings and PlantGL vectors using
``ParamModuleWithArguments`` and a ``std::variant``. The core owns
the storage and provides typed access. The backend supplies the value type,
fills the argument list, and chooses which captures it can represent.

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
The standalone CTest project above checks the core contract for an embedding
that links only to ``LPy::core``. The
:download:`C++ embedding example <../../share/examples/lcpp/embed/CMakeLists.txt>`
exercises ``LPy::cpp`` and compiles a model from source. Both consumers can
build against an LPy installation configured with ``-DLPY_BUILD_PYTHON=OFF``.

From the repository root, run the Python suite with the bindings from the
build under test. Run CTest for each build, using the configured build
directories and configuration.

.. code-block:: sh

    python -m pytest -q test
    ctest --test-dir build-python -C Release --output-on-failure
    ctest --test-dir build-native -C Release --output-on-failure

C++ model headers
-----------------

LPy includes ``<lpy/model/model.h>`` in every generated C++ model. The same
header is installed with the native runtime and can be included explicitly
from model helper headers. The ``lpy::model`` namespace provides ``Module``,
``String``, ``Scalar``, ``Capture`` and the callback types, including
``DerivationEvent`` and ``HookScene``. Existing ``.lcpp`` models can continue
using their existing names.

Callbacks in a C++ model
------------------------

A ``.lcpp`` model can define optional C++ functions named ``Start``, ``StartEach``,
``EndEach``, ``End``, ``StartInterpretation``, ``EndInterpretation`` and
``PostDraw``. Place them in the host code of the model. Each function can take
no argument or a ``DerivationEvent&``.

.. code-block:: cpp

    void StartEach(DerivationEvent& event) {
        if (event.iteration == 2) event.useGroup(1);
    }

The event provides the current iteration number and the number of modules in
the current chain as ``size``. It can select a rule group, change the direction
with ``forward()`` or ``backward()``, or request an early stop with ``stop()``.
Group and direction changes made in ``StartEach`` apply to that step.
Call ``event.frameDisplay(false)`` in a derivation hook to skip the current
step's refresh during animation or recording.
``PostDraw`` runs after a successful call to the plotter. A callback exception
reports the callback name and the model filename.

Use ``event.tree`` to inspect the live chain. Reading a module returns a copy.
Write it back with ``replace(index, module)`` after modifying its fields.
``insert(index, module)``, ``erase(index)`` and ``append(module)`` edit the chain
directly. Derivation callbacks edit the working chain. Interpretation
callbacks edit the working chain of the interpretation. When used with
``sceneInterpretation`` or ``plot``, that chain is a copy. ``PostDraw``
sees a read-only chain.

.. code-block:: cpp

    void EndEach(DerivationEvent& event, const HookScene& scene) {
        if (scene && !scene.empty()) event.tree.append("F", {1.0});
    }

``EndEach`` and ``End`` can take a ``HookScene`` as a second argument or request
it through ``event.scene()``. The scene is available for a displayed frame and represents the chain at
callback entry. A missing scene converts to
``false``. The view exposes ``size()``, ``shapeId(index)`` and a borrowed PlantGL
scene pointer through ``nativeHandle()``. Scene and tree views are valid only
during the callback.

Both callbacks can edit the scene with ``erase(index)``, ``clear()`` or
``append(otherScene, index)``. To replace it, return a ``HookScene`` or call
``event.replaceScene(scene)``. Use ``event.makeScene()`` to start with an
empty scene or ``event.renderScene()`` to interpret the current, possibly
edited chain.

.. code-block:: cpp

    HookScene End(DerivationEvent& event, const HookScene& scene) {
        auto result = event.makeScene();
        if (scene && !scene.empty()) result.append(scene, 0);
        return result;
    }

.. _cpp-interpretation-hook-returns:

Both ``StartInterpretation`` and ``EndInterpretation`` may return a
``lpy::model::String`` of turtle commands. The commands run before or after
the model's interpretation, respectively.

.. code-block:: cpp

    lpy::model::String StartInterpretation() {
        return {{"F", {1.0}}};
    }

    lpy::model::String EndInterpretation(DerivationEvent&) {
        return {{"F", {2.0}}};
    }

``interpret()`` includes these commands in the returned tree.
``sceneInterpretation()`` draws them in the same order.

Scene returned by derivation hooks
----------------------------------

Both backends publish a scene as soon as a derivation hook supplies one.
``End`` without a return value keeps the scene from ``EndEach``, including
an explicitly empty scene. A hook can edit its scene argument in place.
To publish the edited scene from ``End`` when ``EndEach`` already published
a scene, return it explicitly. When no scene has been published, the
scene supplied to the callback can become the cached scene. The cache is
reset at the start of a derivation call and before each step.

.. list-table::
   :header-rows: 1

   * - Effect
     - Python model
     - C++ model
   * - Keep the current scene
     - Omit the return value or return ``None``.
     - Return from a ``void`` hook without replacing or clearing the scene.
   * - Publish a replacement
     - Return ``scene`` or ``(tree, scene)``.
     - Return a non-null ``HookScene`` or call ``event.replaceScene(scene)``.
   * - Recompute at the next plot
     - Return ``tree`` or ``(tree, None)``.
     - Call ``event.clearScene()``. Edit ``event.tree`` as needed.

``getLastComputedScene()`` returns the retained scene, ``None`` in Python
or a null pointer in C++ when no scene is cached. Use ``system.plot(tree,
True)`` to reuse it when available. An empty scene is drawn as empty, while
a cache miss renders the supplied tree. Rendering or plotting a fresh scene
leaves this cache intact.

Graphical Parameters Manipulation
=====================================

The L-Py GUI makes it possible to define graphical parameters by the user and usable within the simulation. For this, some code are defined at the end of the Lsystem code. In addition to the variables defined in its namespace, it is possible to have access to the predefined graphical parameters of an Lsystems using some globals variables:

.. code-block:: python
    
    lsystem = Lsystem("myfile.lpy")
    # A list of scalar object that defined type, value and bounds
    # of every graphical scalar parameters
    print lsystem.__scalars__ 

    # A list of information on graphical objects. 
    # It is a list of panel. 
    # A panel is a tuple with panelinfo and list of objets. 
    # Objects are defined as a tuple with a type and the object. 
    # Panelinfo is a dictionnary of properties.
    print lsystem.__parameterset__ 

To write parameters at the end of an Lsystem code, it is possible to use function defined in openalea.lpy.simu_environ

.. code-block:: python
    
    from openalea.lpy.simu_environ import initialisationFunction
    from openalea.lpy.gui.scalar import IntegerScalar

    lc = LsysContext()
    # Setting the options of Lsystem execution
    lc.options.setSelection('Module declaration',1)

    # Defining graphical scalar parameter
    scalars = [IntegerScalar('default_scalar', 1, 0, 100)]

    initcode = initialisationFunction(lc, scalars = scalars, 
                           visualparameters = None,
                           colorlist = None,
                           referencedir = savedir)


