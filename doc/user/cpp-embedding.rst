Embedding L-Py in C++
#####################

Install the native SDK
======================

Use the installed SDK when a C++ application needs to load and run
L-Py models. An installation configured with
``-DLPY_BUILD_PYTHON=OFF`` provides the core and native runtime.
It requires the PlantGL headers and C++ libraries, Qt Core and Boost
headers. If those dependencies are outside the default CMake search
paths, supply their installation prefixes through ``CMAKE_PREFIX_PATH``
when configuring both the SDK and the consumer.

Run these commands from the L-Py checkout to build and install into
a local prefix.

.. code-block:: bash

   cmake -S . -B build-native -DLPY_BUILD_PYTHON=OFF -DCMAKE_BUILD_TYPE=Release
   cmake --build build-native --config Release
   cmake --install build-native --config Release --prefix "$PWD/lpy-sdk"

If you use the Conda environment from :doc:`installing`, add
``-DCMAKE_PREFIX_PATH="$CONDA_PREFIX"`` to the configure commands.
On Windows include both the Conda prefix and its ``Library``
directory as a semicolon-separated CMake list.

Link a consumer
===============

Find the installed CMake package and link the application to
``LPy::cpp``. It provides the native runtime and links the
core. A consumer using its own backend can link ``LPy::core``
directly, as shown in :doc:`minimal_backend`.

.. code-block:: cmake

   find_package(LPy CONFIG REQUIRED)
   add_executable(my_model main.cpp)
   target_link_libraries(my_model PRIVATE LPy::cpp)

Include ``<lpy/cpp/lsystem.h>`` for the native system and
``<lpy/core/model_loader.h>`` for registry-based loading. These
are application headers. The ``<lpy/model/model.h>`` header and
other model helpers are supplied to generated source at runtime.
See :doc:`cpp-models` for model-side declarations and hooks.

Run the installed example
=========================

The SDK includes an independent CMake project under
``share/lpy/examples/lcpp/embed``. Configure it using the SDK prefix
and the dependency prefixes needed for the original build.

.. code-block:: bash

   cmake -S lpy-sdk/share/lpy/examples/lcpp/embed -B build-example \
     -DCMAKE_PREFIX_PATH="$PWD/lpy-sdk"
   cmake --build build-example --config Release
   ctest --test-dir build-example -C Release --output-on-failure

The test launches the installed example's model and expects
``Result(42)``. A C++17 compiler must be available to the test process
because the example compiles the model at load time. Set ``CXX``
to select a compiler. On Windows, run from an MSVC Developer Command
Prompt when using ``cl.exe``.

The example registers the native backend in an application-local
registry and identifies ``python`` as unavailable. The model
is named ``model.lpy`` and declares ``%language: cpp``.
The declaration takes precedence over the suffix, so the registry
loads it with the registered native backend. When every input uses
C++, the application can instead construct
``lpy::cpp::Lsystem system(filename)`` to choose that backend
explicitly.

.. literalinclude:: ../../share/examples/lcpp/embed/main.cpp
   :language: cpp

Download the example's :download:`CMake project <../../share/examples/lcpp/embed/CMakeLists.txt>`,
:download:`application <../../share/examples/lcpp/embed/main.cpp>` and
:download:`model <../../share/examples/lcpp/embed/model.lpy>` to use
them outside the checkout.
