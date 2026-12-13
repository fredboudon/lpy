Add a backend with the installed L-Py core
==========================================

Start with ``test/core/minimal_backend/``. The example reads this model,
derives three generations and sends the last tree to a PlantGL turtle.

.. literalinclude:: ../../test/core/minimal_backend/parameters.lmin
   :language: text

Build and run
-------------

From the repository root, use a C++17 compiler, CMake and Ninja. Here
``CONDA_PREFIX`` points to PlantGL, Boost headers and Qt 5 Core. On macOS
use the Xcode SDK. Omit the SDK setting and both sysroot arguments on
other platforms.

.. code-block:: sh

   export SDKROOT=/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk
   D=$(mktemp -d)
   S=$(mktemp -d)
   cmake -S . -B "$D/OFF" -G Ninja -DCMAKE_BUILD_TYPE=Release \
     -DCMAKE_OSX_SYSROOT="$SDKROOT" -DCMAKE_PREFIX_PATH="$CONDA_PREFIX" \
     -DBUILD_TESTING=ON -DLPY_BUILD_PYTHON=OFF
   cmake --build "$D/OFF" -j6
   cmake --install "$D/OFF" --prefix "$S/sdk"
   cmake -S test/core/minimal_backend -B "$S/consumer" -G Ninja \
     -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_SYSROOT="$SDKROOT" \
     -DCMAKE_PREFIX_PATH="$S/sdk;$CONDA_PREFIX" -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE
   cmake --build "$S/consumer" --verbose
   ctest --test-dir "$S/consumer" -V --no-tests=error

The separate CMake project uses ``find_package(LPy CONFIG REQUIRED)``
and links only ``LPy::core`` (PlantGL is public). Package discovery still
checks Boost and Qt. The example uses installed ``<lpy/core/...>`` headers.
It needs no Python SDK. The native backend in ``src/cpp/cpp/`` builds as
``LPy::cpp``. Python support in ``src/cpp/python/`` uses the native backend
for mixed rules and conversions. The bindings live in ``src/wrapper/``.

Adapt main.cpp
--------------

1. Define your value type and use ``ParamModuleWithArguments<Value>``.
   Connect ``MatchingValues`` to its parameter list. An ``AxialTree`` owns
   modules and shares storage until editing. Copy values you retain from
   borrowed argument lists. Keep adapter code alive while any tree uses it.

2. Derive ``System`` from ``SystemExecution<System, Rule, std::vector<Value>>``.
   Return a stable context from ``backendContext()``, build modules in
   ``makeBackendModule`` and provide ``turtleFallbackAdapter()`` for empty
   queries. The engine scopes the active context and restores it on exit.
   See the :doc:`execution contract <../backend-execution-contract>` for
   lifecycle hooks and error handling.

3. Give ``System`` a unique ``modelLanguage``, ``modelExtensions`` and a
   ``loadModelSource`` factory. Register it in the application as in
   ``checkModelLoading``.

   .. literalinclude:: ../../test/core/minimal_backend/main.cpp
      :language: cpp
      :start-at: core::ModelLoaderRegistry<> registry;
      :end-at: registry.registerUnavailable
      :dedent: 4

   Call ``registry.load(filename)``. The suffix selects ``minimal`` for
   ``parameters.lmin``. In ``parameters.lcpp``, the first line
   ``%language: minimal`` overrides the unavailable C++ backend. Place
   this header before any host-specific comments.

4. In ``reloadModel``, validate the header with ``takeModelLanguage``.
   Pass ``scanLayout`` and a ``HostPolicy`` via ``ParseOptions`` to
   ``parseDocument``. Mask comment text with spaces, keeping ``!``, byte
   offsets and newlines. Use the same marker for L-strings.

5. In ``SourceBuilder::prepareRule``, parse the predecessor with
   ``PatternParser``. Use ``parseLstring`` for successors and compile
   ``[[x+1]]`` into an operation on the first capture. Own the compiled
   values in the rule body. Implement ``clone``, ``consider`` and
   ``execute`` as in ``Rule``. Pass the syntax tree to ``LsystemBuilder``
   inside ``reloadPreparedModel`` and publish staged declarations only
   on success. Report ``ParseError`` with the filename and original line.

Check the result
----------------

Both valid files print the following lines. The query ``GetPos`` appears
as ``?P`` after the turtle moves five units.

.. code-block:: text

   A(1) -> B(2) -> A(4) -> B(5)
   F(5) ?P(0,0,0) -> F(5) ?P(0,0,5) (1 shape)

The test also expects ``malformed.lcpp`` to report
``line 8: expected an integer in minimal expression``. After failed
reloads the previous model must still derive ``B(5)``.
