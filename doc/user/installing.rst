Installing L-Py
###############

Install the Conda package
=========================

With Conda installed, create and activate an environment for L-Py. The
``openalea3`` channel supplies L-Py and ``conda-forge`` supplies dependencies.

.. code-block:: bash

   conda create -n lpy -c openalea3 -c conda-forge openalea.lpy
   conda activate lpy

Verify that the active Python can import the package, then launch Studio
from the same environment.

.. code-block:: bash

   python -c "import openalea.lpy; print(openalea.lpy.__file__)"
   lpy

You can also run models headlessly with Python, as shown in the
:doc:`tutorial`. The available backends depend on the installed build.
The source build below includes the Python and C++ backends by default.

Build the Python package from source
====================================

Use this route to work with a specific checkout. The repository's backend CI
environment supplies Python, PlantGL, Qt, Boost, CMake, Ninja and pytest.
Install a C++17 toolchain for your platform. On macOS, use the Xcode command
line tools. On Windows, run from an MSVC Developer Command Prompt and
activate Conda there.

.. code-block:: bash

   git clone https://github.com/fredboudon/lpy.git
   cd lpy
   conda env create -f .github/backend-ci-environment.yml
   conda activate lpy-ci

L-Py builds its Python extension using CMake through scikit-build-core. On
Linux and macOS, pass the active Conda prefix to CMake when installing the
checkout.

.. code-block:: bash

   python -m pip install . -C "cmake.define.CMAKE_PREFIX_PATH=$CONDA_PREFIX"

In the Windows Developer Command Prompt, include both Conda prefixes.

.. code-block:: bat

   python -m pip install . -C "cmake.define.CMAKE_PREFIX_PATH=%CONDA_PREFIX%;%CONDA_PREFIX%\Library"

From the repository root, run the focused language and grammar tests
against the installed checkout. Install Lark to enable the
grammar tests.

.. code-block:: bash

   conda install -c conda-forge lark
   python -m pytest -q test/test_model_language.py test/test_grammar_compatibility.py

To reproduce the backend CI builds and tests, run the following commands
from the same environment. The Python check stages its own build and
excludes the legacy interactive GUI tests.

.. code-block:: bash

   python test/run_backend_ci.py python
   python test/run_backend_ci.py native

Install the native C++ SDK
==========================

A C++ application can link ``LPy::cpp`` to load and run native models.
A native-only build uses ``-DLPY_BUILD_PYTHON=OFF`` and needs PlantGL, Qt
Core and Boost headers. See :doc:`cpp-embedding` for the installed SDK
and example application.

Loading a C++ model requires a C++17 compiler at runtime. Set ``CXX`` to
choose the compiler if needed. On Windows, activate the MSVC tools before
loading a model with ``cl.exe``. See :ref:`compiled_cpp_models` for the
model workflow.
