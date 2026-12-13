.. image:: https://img.shields.io/badge/License-GPL-blue.svg
   :target: https://opensource.org/licenses/GPL-3.0

.. image:: https://github.com/openalea/lpy/actions/workflows/openalea_ci.yml/badge.svg
    :target: https://github.com/openalea/lpy/actions/workflows/openalea_ci.yml
    :alt: Github Actions Continuous Integration Status

.. image:: https://ci.appveyor.com/api/projects/status/8bd8xhc9wy0bee0k/branch/master?svg=true
   :target: https://ci.appveyor.com/project/fredboudon/lpy
   :alt: AppVeyor Continuous Integration Status

.. image:: https://readthedocs.org/projects/lpy/badge/?version=latest
    :target: https://lpy.readthedocs.io/en/latest/?badge=latest
    :alt: Documentation Status


=======
L-Py
=======

L-systems were conceived as a mathematical framework for modeling growth of plants. 
L-Py is a simulation software that mixes L-systems construction with the Python high-level modeling language. 

In addition to this software module, an integrated visual development environment has been developed that facilitates the creation of plant models.
In particular, easy to use optimization tools have been integrated. 
Thanks to Python and its modular approach, this framework makes it possible to integrate a variety of tools defined in different modeling context, in particular tools from the OpenAlea platform. Additionally, it can be integrated as a simple growth simulation module 
into more complex computational pipelines.

**L-Py** is released under a **CeCILL** license, which is compatible to the **GNU GPL**.

.. image:: doc/_images/screenshot2-3d.png
    :scale: 50% 

=======
Gallery
=======

.. image:: doc/_images/gallery/gallery.png
    :scale: 50% 

Examples of models created with L-Py. Images credits: C. Godin, J. Chopard, F. Boudon. Models credits: C. Godin, F. Boudon, F. Normand, I. Grechi, E. Costes, M. Beziz, Y. Caraglio et al.

=============
Installation
=============


``L-Py`` distribution is based on the ``conda`` software environment management system.
To install conda, you may refer to its installation page: https://docs.conda.io/projects/conda/en/latest/user-guide/install/

To install L-Py, you need to create an environment (named for instance lpy) :

.. code-block:: bash

        >>> conda create -n lpy openalea.lpy -c openalea3 -c conda-forge

The package ``openalea.lpy`` is retrieved from the ``openalea3`` channel (developement) and its dependencies will be taken from ``conda-forge`` channel.

Then, you need to activate the L-Py environment

.. code-block:: bash

        >>> conda activate lpy

And then run L-Py

.. code-block:: bash

        >>> lpy

CMake library targets
---------------------

Use ``find_package(LPy CONFIG REQUIRED)`` and link to ``LPy::cpp`` in a C++
application that runs ``.lcpp`` models. Configure LPy with
``-DLPY_BUILD_PYTHON=OFF`` for a native installation. PlantGL, Qt Core and
Boost headers are required. If they are installed outside the default CMake
search paths, add their prefixes to ``CMAKE_PREFIX_PATH`` when configuring
LPy and the application.

.. code-block:: cmake

    find_package(LPy CONFIG REQUIRED)
    target_link_libraries(my_app PRIVATE LPy::cpp)

The standalone example in ``share/examples/lcpp/embed`` loads a model with
a ``%language: cpp`` header through the registry. It is also installed under
``share/lpy/examples``.

.. code-block:: shell

    cmake -S . -B build-native -DLPY_BUILD_PYTHON=OFF
    cmake --build build-native --config Release
    cmake --install build-native --config Release --prefix "$PWD/lpy-sdk"
    cmake -S lpy-sdk/share/lpy/examples/lcpp/embed -B build-example -DCMAKE_PREFIX_PATH="$PWD/lpy-sdk"
    cmake --build build-example --config Release
    ctest --test-dir build-example -C Release --output-on-failure

Loading a ``.lcpp`` model requires a C++17 compiler at runtime. Use
``CXX`` to select the compiler executable if needed. On Windows, run from
an MSVC Developer Command Prompt when using ``cl.exe``.

The default build also provides ``lpy-python`` and the Python extension
``__lpy_kernel__``. The CMake target ``lpy`` links the enabled backends.
Applications that previously linked the monolithic shared library by
filename must be relinked against the new libraries.

Validation
----------

The Backend CI workflow builds the native SDK and the Python extension with
CMake on Linux, macOS and Windows. It also checks both CMake targets from an
installed native SDK. The legacy interactive GUI tests are outside the
backend matrix. To run the same checks locally, install the Conda
dependencies in ``.github/backend-ci-environment.yml`` and activate ``lpy-ci``.

.. code-block:: shell

    python test/run_backend_ci.py native
    python test/run_backend_ci.py python

=============
Documentation
=============

Documentation is available at `<http://lpy.readthedocs.io/en/latest/>`_

Help and Support
----------------

Please open an **Issue** if you need support or you run into any error (Installation, Runtime, etc.).
We'll try to resolve it as soon as possible.

=============
Authors
=============

L-Py was mainly developped by Frédéric Boudon with different contributions from Christophe Godin, Christophe Pradal et al.


==============
Citation
==============
If you find our work useful in your research, please consider citing:

   - F. Boudon, T. Cokelaer, C. Pradal, P. Prusinkiewicz and C. Godin, L-Py: an L-system simulation framework for modeling plant architecture development based on a dynamic language, Frontiers in Plant Science, 30 May 2012.


