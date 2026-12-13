.. _lpy_minimal_backend:

Add a backend with the installed L-Py core
==========================================

The standalone example in ``test/core/minimal_backend`` implements
an application-local language with integer expressions and a small set
of L-Py constructs. Use it to trace how a backend provides values, rules,
loading, and turtle access through the installed C++ SDK. Each checkpoint
below corresponds to code executed by the example's CTest test.

To adapt the example outside the repository, put these files together
in one directory and use that directory as the consumer's source path.

* :download:`CMakeLists.txt <../../test/core/minimal_backend/CMakeLists.txt>`
  and :download:`main.cpp <../../test/core/minimal_backend/main.cpp>`
* :download:`parameters.lmin <../../test/core/minimal_backend/parameters.lmin>`,
  :download:`parameters.lcpp <../../test/core/minimal_backend/parameters.lcpp>`
  and :download:`malformed.lcpp <../../test/core/minimal_backend/malformed.lcpp>`

Build the SDK and its consumer
------------------------------

Use CMake 3.20 or newer, a C++17 compiler, Ninja, PlantGL, Boost headers,
and Qt Core. Set ``CONDA_PREFIX`` to the environment containing the
dependencies, or substitute their CMake search prefixes. From the
repository root, install the SDK into a temporary prefix and configure
the fixture as a separate CMake project.

.. code-block:: sh

   build_dir=$(mktemp -d)
   install_dir=$(mktemp -d)
   cmake -S . -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release \
     -DCMAKE_PREFIX_PATH="$CONDA_PREFIX" -DLPY_BUILD_PYTHON=OFF
   cmake --build "$build_dir" --parallel
   cmake --install "$build_dir" --prefix "$install_dir/sdk"

   cmake -S test/core/minimal_backend -B "$install_dir/consumer" -G Ninja \
     -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$install_dir/sdk;$CONDA_PREFIX" \
     -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE
   cmake --build "$install_dir/consumer" --verbose
   ctest --test-dir "$install_dir/consumer" -V --no-tests=error

On macOS, choose an SDK supported by the linker. For a full Xcode
installation, set the following before building and running the tests.

.. code-block:: sh

   export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
   export SDKROOT="$(xcrun --sdk macosx --show-sdk-path)"

Pass ``-DCMAKE_OSX_SYSROOT="$SDKROOT"`` to both configure commands.

The consumer links only ``LPy::core`` and includes its installed
``<lpy/core/...>`` headers. The installed package configuration still
discovers Boost and Qt because it exports the native runtime target
``LPy::cpp`` as well. The example runs with Python discovery disabled.
See the `consumer CMake project`_ and the `installed package configuration`_.

Run an in-memory rule
---------------------

Start with the three host types in the fixture. The module uses
``ParamModuleWithArguments<Value>`` where ``Value`` can hold an
integer, string, or PlantGL vector. ``MatchingValues`` supplies a
pattern and capture policy and reads the module's argument list.
The rule inherits ``MatchingRule<RuleBackend>``. Its ``clone``
copies the stored callable, ``consider`` stores its filter, and
``execute`` returns production through the shared buffer scope.
The context inherits ``LsysContextWithProduction`` to support
``nproduce``.

The system inherits ``SystemExecution<System, Rule, std::vector<Value>>``.
It returns the owned context from ``backendContext()`` and implements
``makeBackendModule`` by resolving a module class and appending the
supplied values. The shared entry points scope context activation and
restore the previous context when they exit. See the
:doc:`execution contract <../backend-execution-contract>` for callback
and value ownership.

In ``main``, register a production rule for ``Shoot(length,-,label)``.
The ``-`` field consumes a parameter without capturing it. The rule
buffers ``Mark(label)`` through ``nproduce`` and returns
``Advance(length + 1)``. The registered interpretation rule turns
``Advance`` into ``F`` followed by ``GetPos``.

.. literalinclude:: ../../test/core/minimal_backend/main.cpp
   :language: cpp
   :start-at: system.setAxiom(AxialTree{system.makeModule("Shoot"
   :end-before: Context outer;
   :dedent: 4

The test derives from ``Shoot(2,0,"green")`` and checks that
``Mark("green")`` precedes ``Advance(3)`` and that the caller's
context is current again. It checks the resulting commands and a
one-shape scene separately.

Register and load a model
-------------------------

The registry belongs to the application. The backend advertises the
language identifier ``minimal`` and suffix ``.lmin``, and its
``loadModelSource`` factory constructs and loads a system. Register the
factory under its advertised language. The fixture reserves ``cpp`` as
unavailable so it can also test precedence against a known suffix.

.. literalinclude:: ../../test/core/minimal_backend/main.cpp
   :language: cpp
   :start-at: core::ModelLoaderRegistry<> registry;
   :end-at: registry.registerUnavailable
   :dedent: 4

When ``registry.load(filename)`` reads ``parameters.lmin``, the
suffix selects the backend. In ``parameters.lcpp``, the first line
``%language: minimal`` takes precedence over the ``.lcpp`` suffix.
Put the header before the fixture's ``!`` comments so it can be read
before the registry has chosen a host scanner.

.. literalinclude:: ../../test/core/minimal_backend/parameters.lmin
   :language: text

Lower the parsed model
----------------------

In ``reloadModel``, validate any language header with
``takeModelLanguage``. Give ``parseDocument`` a layout scanner and
set ``ParseOptions::policy``. The fixture's scanner keeps its
``!`` comment marker and masks the remaining comment text with
spaces, preserving byte offsets and newlines. The policy disables
inline rule bodies, and L-string parsing uses the same comment marker.

``SourceBuilder::prepareRule`` uses ``PatternParser`` for the
predecessor and checks that it has one module with one named capture.
``parseLstring`` reads each successor module and its argument spans.
The backend translates ``[[x+1]]`` to an integer operation on the
capture and stores that operation and the referenced module class in
the rule body. The body owns the values it needs after the source
document goes out of scope. The fixture's input language supports
integer literals, the captured value, and addition or multiplication by an
integer. Validation rejects unsupported contexts, filters, groups, and
arbitrary host code in model files.

The fixture uses the direct ``LsystemBuilder::build`` path with
``reloadPreparedModel``. The shared builder assembles the temporary
model and the publication callback installs its staged declarations.

.. literalinclude:: ../../test/core/minimal_backend/main.cpp
   :language: cpp
   :start-at: const auto document = syntax::parseDocument
   :end-before: } catch (const syntax::ParseError& error) {
   :dedent: 8

Run turtle commands and check rollback
--------------------------------------

``TurtleValues`` adapts module fields to ``render::TurtleArguments``.
It reads the represented scalar and object types and writes query
results through the module's writable argument list. Register the
adapter for the module layout via ``ArgumentPresentation`` and return
it from ``turtleFallbackAdapter()`` for modules without their own
adapter. The example checks the generated geometry and then runs
``applyTurtleQueries`` on the command tree to inspect the written
query values. Both valid fixture files print the following lines.

.. code-block:: text

   A(1) -> B(2) -> A(4) -> B(5)
   F(5) ?P(0,0,0) -> F(5) ?P(0,0,5) (1 shape)

The query name ``GetPos`` is displayed as ``?P``. It records the
position after the turtle moves five units. There is also a separate
check that a read-only adapter reports a write error for queries.

The failure case loads ``malformed.lcpp``, whose rule contains the
incomplete expression ``[[x+]]``. CTest checks for the original
filename and ``line 8: expected an integer in minimal expression``.
After failed ``read`` and ``setCode`` calls, it checks that the
previous filename and declaration of ``B`` are still active and
that the model still reaches ``B(5)``. See the `fixture source`_ for
the assertions and :doc:`../developer/parsing-and-loading` for the
built-in backends' load paths.

.. _consumer CMake project: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/core/minimal_backend/CMakeLists.txt
.. _installed package configuration: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/cmake/LPyConfig.cmake.in
.. _fixture source: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/core/minimal_backend/main.cpp
