# L-Py backend execution contract

## Execution

`core::Lsystem` owns the axiom, rule groups and execution guard. It defines
iteration, rule priority, directional traversal and the polymorphic production
path. `core::RuleExecution<Rule>` adds typed matching, production, recursive
decomposition and interpretation, debugger callbacks and optional parallel
production. `core::SystemExecution<Backend, Rule, ModuleArguments>` connects
these algorithms to a host. Its frame and interpretation mixins reuse the same
engine. The existing `test/core/minimal_backend/main.cpp` uses this interface
for both manual rule registration and model loading. See the
[standalone tutorial](user/minimal_backend.rst) for the installed SDK
consumer and its executable checkpoints. The
[Developer Guide](developer/architecture.rst) describes how the shared
engine, built-in backends, and bindings fit together.

Derive the host from its own `SystemExecution` specialization. Private hooks
can grant friendship to the base and to the frame and interpretation mixins,
as in the C++ and Python systems. The hook checks in member bodies see the
completed CRTP type. A loadable host also supplies its parser policy and can
register its loader and suffixes through the model registry. The registry
is owned by the application. `registerBackend<Backend>()` uses
`Backend::modelLanguage`, optional `Backend::modelExtensions`, and
`Backend::loadModelSource(source, filename)`. Applications that need a
specific return type can pass a wrapper to registration. An explicit leading
`%language:` header takes priority over suffix lookup. Validate an explicit
header against the chosen backend when a caller invokes `read` or
`setCode` on a concrete system.

`resolveLanguage(source, filename)` uses the same lookup as `loadSource`
without invoking a loader. A caller can supply a registered fallback language
for source with no declaration and no recognized suffix.

| Hook | Contract |
| --- | --- |
| `Context& backendContext() const` | Return a stable mutable lvalue derived from `LsysContext`, owned by the system or otherwise valid throughout every operation. Use `LsysContextWithProduction` for `nproduce`. Scoped operations activate it and restore the previous context on return or exception. |
| `ParamModule makeBackendModule(const std::string&, const ModuleArguments&) const` | Construct an owning module or a typed subclass. The supplied values are borrowed for the call. Resolve names in the active context and report invalid names or values through the host error path. |
| `turtleFallbackAdapter() const` | Supply a `render::TurtleAdapter` for commands and query writes on modules without a layout adapter. It is also used by the production query path. Adapter callbacks and the code they call must remain valid while in use. |
| `void reloadModel(source, const std::string& filename, ...)` | Implement this for `read` and `setCode`. Accept the source passed by the entry point and any forwarded host options. Parse, lower and compile in the backend, then install the axiom, context bindings and owned backend resources together. |

`reloadPreparedModel` prepares an isolated `Lsystem`, validates all incoming
rule kinds, then runs the backend's publication callback and swaps the shared
derivation. Publication must be atomic or restore its own changes if it
throws. `reloadWorkingModel` checkpoints the shared derivation and context
for hosts that execute against the live model. Its load callback returns true
on success. False or an exception restores the checkpoint through the supplied
namespace and resource restorers. Restorers must be able to run during
failure handling. Host code can still have external effects outside those
checkpoints.

The [load traces](developer/parsing-and-loading.rst) show how the built-in
backends preserve source locations and apply these two reload strategies.

### Compiling a native Studio document

Create a `CppCompilation(source, filename)` on the model thread to capture the
parser's module names and the compiler environment. Call `compile()` once on a
worker. It prepares the source and build plan and runs the toolchain. The Python
binding releases the GIL for this operation and for `cached.isCurrent(candidate)`.
A candidate captures inputs for a new request. Keep the prepared compilation
alive while checking or loading it.

Call `load()` on the constructing thread. Each load owns a separate copy of the
compiled library, so a new Run can reset C++ globals and context state without
recompilation. Step and a resumed animation use their existing engine and tree.
Rules, hooks and typed native values retain ownership of the library whose
functions they call. A build failure leaves the previously displayed engine,
tree and scene available.

The cache is per document, not a persistent binary cache. Reuse requires the
same source, filename, relevant module-name resolution, compiler driver path
and contents, compiler environment, model include directory, and preprocessed
source digest. Re-running preprocessing at the original generated source path
detects changes even when header timestamps are preserved, an earlier include
directory gains a header, or `__has_include` changes. The compiler builds the
very snapshot that was hashed, so edits between preprocessing and code
generation cannot produce a falsely validated library. A driver replaced
during compilation makes the result non-cacheable. If validation is unavailable
(for example with implicit MSVC `CL` options), Run and Rewind rebuild; a
continuation may still use the already loaded engine for its existing tree.
Changes to downstream toolchain binaries or external libraries that leave the
driver and preprocessed output unchanged are not tracked.

Studio serializes compilations per window. It associates each request with the
simulation, document generation, source and filename. Editing, closing, changing
the path or stopping invalidates the request before cancellation. A background
tab can finish compiling. Studio checks the document snapshot before delivering
results or diagnostics, and revalidates successful background builds before
execution. Timed frames, library loading, derivation, native hooks and viewer
operations execute on the Qt thread. Stop can cancel a build or the next
animation frame. On Unix cancellation terminates the compiler process group;
on Windows Studio discards the result and waits for the compiler to finish.
A running native call returns at its own boundary.

### Optional `SystemExecution` overrides

- `clearBackendState()` for host resources after the shared derivation,
  scene and context clear. Final destruction should release owned resources
  with the host runtime still active.
- `reportModelReadError(filename, error) const` for read diagnostics and
  `restoreModelAfterLoadError(const std::function<void()>&)` for restoring a
  failed load while a host exception is pending.
- `dispatchDerivationHook(DerivationHook, AxialTree&)` returning
  `render::HookSceneResult`, `beforeDerivationStep(AxialTree&)`,
  `afterDerivationStep(AxialTree&)`, `validateRuleGroup(std::size_t) const`
  and `postDraw(const AxialTree&) const`. The defaults use context lifecycle
  hooks, selection and cached scenes. Treat the trees and event data as
  borrowed during callbacks.
- `prepareInterpretationRuleArguments() const` and its `(PGL::Turtle&) const`
  overload returning `PrepareInterpretationArguments`, the callback type
  for amending typed captures. Also available are `interpretationTurtle() const`,
  `productionQueryTurtle() const`, `turtleErrorHandler()` and
  `activateContextForDirectInterpretation() const`. The defaults supply
  fresh turtles, an invalid-argument error function and context activation.

## Rules and model building

A typed rule derives from `LsysRule` and provides the typed API used in
`RuleExecution`. The supported implementation path is
`MatchingRule<RuleBackend>`, where `RuleBackend::Matching` selects a
`MatchingEngine`. Its policy defines pattern and capture types and extraction
from a `ParamModule`. `MatchingBackendDefaults` supplies common matching
behavior. `ModuleArgumentReader<List>` handles an exact argument layout.
Supply a checked conversion path for any foreign layout the backend accepts.
A rule backend can customize assembly with
`static void append_captures(Arguments&, Captures&&)` or a compatible
overload. Otherwise the engine appends captures in order using the argument
container's append operation from the matching policy.

Implement `std::unique_ptr<core::LsysRule> clone() const` to return a non-null
copy preserving the concrete rule type. A clone owns its executable resources
or shares their ownership. In `MatchingRule`, implement
`std::optional<Production> execute(const Arguments*) const`. The argument
pointer is borrowed for the call and can be null for execution without
captures. `std::nullopt` declines the match. An engaged empty production
accepts the match and consumes its predecessor. Use `executeProduction`
or `executeProductionWithQuery` to scope pending production and query state.
C++ exceptions propagate through the execution guard. A typed debugger can
opt to handle a rule exception through `recoverProductionError`. Debug
callbacks receive borrowed tree positions and typed captures for the duration
of the callback.

By default, typed systems accept their own rule type in all sections.
`bool acceptsForeignProductionRule(const LsysRule&) const` can opt in to a
foreign rule type for production. Such rules run through
`LsysRule::rewriteProduction` with that rule's matcher and argument
conversion. If a candidate declines, preserve the output and cursor so the
next candidate can run. Recursive sections require the host rule type.
Imports check every rule in every group before appending clones, including
self-import. Rule compatibility and argument compatibility are separate. A
mixed tree can be stored and edited by the core, while an attempted match can
fail on a field the executing rule cannot read. The Python host currently
accepts native production rules and shares native conversion code. The C++
host accepts C++ rules. `supportsParallelSource` defaults to false. Enable
it only for inputs whose layout callbacks and values are safe on workers.
Parallel execution requires more than one requested worker and source module,
eligible rules, no debugger or cut modules, and no pending output in the
production context. The
[production trace](developer/execution-and-rendering.rst#parallel-production)
describes the built-in eligibility checks and the sequential fallback.

`LsystemBuilder<Rule>` resolves common AST structure, rule groups, filters
and declaration order. The builder calls `Rule::consider(Filter)` even for
an empty filter. A builder backend provides
`moduleDeclarations()`, `evaluateScale(const ModuleNode&)`,
`missingBase(name, line)`, `resolveFilter(const FilterNode&)`,
`evaluateGroup(const GroupNode&)`, `evaluateNumeric(const NumericDirectiveNode&)`,
`prepareRule(const RuleNode&, id, group, prefix)` and
`std::optional<AxialTree> readAxiom()`. A missing base must be reported before
metadata installation. The direct path also provides `lower(node)` for
other node kinds and `compile()` before axiom installation. The staged path
provides `prepare(const SyntaxTree&, LsystemBuildPlan&)` and fills the
ordered phases with pointers borrowed from the tree. `LsystemBuildNotifications`
supplies defaults for `finishBindings`, `modulesAdded`, `filterResolved`,
`ruleAdded` and `finish`. Backends own host compilation and evaluation,
including errors and source locations.

A `SourceDocument` owns the original source, the layout text and the AST.
Supply a layout scanner and matching `HostPolicy`. Preserve the byte
positions and line boundaries needed by `SourceSpan`. Keep the document
alive during lowering and give the installed rules ownership of any values
they will need after the document is released.

## Turtle adapters

The core selects a `TurtleAdapter` from the module's argument layout.
`ArgumentPresentation<List>` can associate an adapter with a specific list
type. The system's `turtleFallbackAdapter()` supplies the path for modules
without a layout adapter. It can also handle a command with no argument
block, such as a query whose output fields the adapter must create.

`TurtleAdapter::fromArguments<T>()` connects a `TurtleArguments` view to
the command dispatcher. Implement the checked reads of values your layout
supports. For writable query commands, implement the write operations
needed by the layout, such as writing scalar fields or appending a vector.
The base view reports an error for a query that requires a write operation
the adapter does not provide. See the [standalone tutorial's turtle
checkpoint](user/minimal_backend.rst#run-turtle-commands-and-check-rollback).

## Trees and parameters

`AxialTree` is an `AxialSequence<ParamModule>`. Structural operations such
as nested bracket traversal, directional insertion, concatenation, slicing
and replacement work on the same representation for all backends. Tree
copies share storage until editing. A mutable borrowed module or iterator
pins its storage block. Copying a tree with live views copies the sequence,
and structural edits detach from the views. A raw reference or iterator
requires the usual storage and mutation discipline.

Each module holds a reference-counted argument block with a concrete layout.
Editing a shared block copies its list. Values follow the list's copy
semantics, so copying a list of Python references copies the references and
keeps the same Python objects. Layout equality compares like layouts and
treats zero-argument modules with the same class as equal across layouts.
Typed reads and edits require the matching layout, and a mismatched layout
raises `std::bad_cast`. Optional `ArgumentConversion<List>` and
`ArgumentPresentation<List>` specializations provide field conversion,
formatting and turtle access. `ArgumentNames<List>` can supply layout-specific
field names. A typed read returns a borrowed list. Copy or take an owning
value when retaining a field beyond mutation or destruction of the module.

Native heap records use `ParameterRecord`. A write detaches shared or
externally owned records through the descriptor's clone operation. An owned
extracted object keeps the record and model library alive, including the
code that destroys the value. Raw native field views borrow the record.
Only eligible trivial scalar records use inline storage. A third-party
layout must keep its own callbacks and value destructors available for as
long as a module can reach them.

Python conversion and display live in the Python backend and bindings.
Destroy C++ objects carrying Python values while the original interpreter
is active and with the GIL held. Compiled Python rules share the successor
templates from their compilation, so copying rules retains those templates
after clearing, reloading or destroying the source system. Python callables
retain their globals after source destruction. Python functions in the
model namespace that directly reference `pproduce` also retain the templates
through a shared capsule on the function (`__lpy_productions__`). This covers
a host helper saved separately from its rules. Keep this attribute intact.
The borrowed `__lsystem__` binding is removed when a system is destroyed
or its context is replaced. A successful reload of a compiled model installs
a new Python context. Existing context handles and copied callables retain
the previous globals. A failed reload keeps the last valid model active.
Explicitly clearing a model still changes its live Python namespace.
Rule-only import leaves declarations and lifecycle hooks in the source.
Python's explicit context import also brings in namespace bindings and
module declarations.
