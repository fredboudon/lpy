.. _compiled_cpp_models:

C++ models
##########

Build and run a native model
============================

A C++ model uses L-Py declarations and rule headers with C++ expressions
and statements. Save it with the ``.lcpp`` suffix or declare
``%language: cpp`` at the top. From Python, use
``openalea.lpy.LsystemCpp(path)`` to select the native backend explicitly,
or use ``openalea.lpy.load_model(path)`` to follow the header and suffix.

Install a C++17 compiler on the machine that runs the model. L-Py compiles
the generated C++ source into a shared library at load time. The compiler
defaults to ``cl`` on MSVC builds and ``c++`` elsewhere. Set ``CXX`` to the
compiler executable or its path to override this choice. With MSVC, run
from a Developer Command Prompt. The runtime looks for the model headers
under the installed prefix or in the originating build tree.

The :download:`branching model <../../share/examples/lcpp/branching.lcpp>`
and :download:`Python driver <../../share/examples/lcpp/branching.py>`
form a runnable pair. Keep them in the same directory. From a repository
checkout, run the driver as follows.

.. code-block:: bash

   python share/examples/lcpp/branching.py --no-viewer

The example prints ``5 derivation steps, 63 PlantGL shapes``. Omit
``--no-viewer`` to display the scene. The driver calls ``derive()`` to
apply production rules and ``sceneInterpretation(tree)`` to apply
interpretation rules and run the PlantGL turtle. Use ``interpret(tree)``
to obtain the command tree.

Edit and run in L-Py Studio
==========================

Choose **File → New C++ model** or open the branching model above. Python
and C++ models can be open in the same window. Studio chooses the backend
from the file suffix and gives an explicit ``%language`` declaration
priority. The C++ editor saves UTF-8 source and uses ``//`` for line comments.

Choose **Run** to compile and derive the current editor contents and display
the resulting PlantGL scene. Compiler diagnostics point to the original
model path and line. If you edit the language declaration, Studio applies
the new backend on execution or saving while keeping the editor's undo history.
Use **Save As** to give a new model its ``.lcpp`` filename.

Host code and typed arguments
=============================

The model declares two modules with ``double`` fields. The rule reads
the length captured from a ``Shoot`` and uses C++ expressions to
compute two branch lengths.

.. literalinclude:: ../../share/examples/lcpp/branching.lcpp
   :language: text
   :lines: 1-13

L-Py includes ``<lpy/model/model.h>`` in the generated source. Model
helper headers can include it directly to use ``lpy::model`` types
such as ``Module``, ``String``, ``Scalar`` and ``Capture``.
The runtime provides these headers to the model compiler. For
application headers and library linking, see :doc:`cpp-embedding`.

A declaration such as ``module Segment(double length)`` gives the
field a native type and a name. From Python,
``system.makeModule("Segment", 2).getParameter("length")`` returns
``2.0``. The native factory accepts numeric, boolean, string and
PlantGL ``Vector3`` arguments from Python. Define and construct
model-specific C++ types in the model. For example, with
``module Segment(double length, Position pos)``, a rule can read the
captured position with ``pos.as<Position>()``. The tree retains the
compiled model while it holds values that depend on the model library.

Producing ``Segment(x)`` forwards the capture with its original
type. Use ``x.as<std::int64_t>()``, ``x.as<std::uint64_t>()``,
``x.as<bool>()`` or ``x.text()`` for a typed read. Numeric captures
also convert to ``double`` for arithmetic and functions that take a
``double``. When mixing captures and literals in a function template,
specify the desired type, as in ``std::max<double>(x, 0.0)``.

A model-defined position used by turtle commands can expose a
``lpy_turtle_coordinates`` getter in the type's namespace. Return
a two- or three-element ``std::array<double, N>``. Add
``lpy_set_turtle_coordinates`` to make the value writable by queries
such as ``GetPos`` and ``GetFrame``.

.. code-block:: cpp

   struct Position { double x, y, z; };

   std::array<double, 3> lpy_turtle_coordinates(const Position& p) {
       return {p.x, p.y, p.z};
   }

   void lpy_set_turtle_coordinates(Position& p, const std::array<double, 3>& coords) {
       p = {coords[0], coords[1], coords[2]};
   }

Model hooks
===========

Place optional hook functions in the C++ host code. The hook names
are ``Start``, ``StartEach``, ``EndEach``, ``End``,
``StartInterpretation``, ``EndInterpretation`` and ``PostDraw``.
Each can take no arguments or a ``DerivationEvent&``. In
``StartEach``, changes to the group or direction apply to the
upcoming step.

.. code-block:: cpp

   void StartEach(DerivationEvent& event) {
       if (event.iteration == 2) event.useGroup(1);
   }

The event exposes ``iteration``, the number of modules at entry
(``size``), and the working chain (``tree``). Reading
``event.tree[index]`` gives a copy. Use ``replace(index, module)``
to write it back after editing it. The tree also supports
``insert(index, module)``, ``erase(index)`` and ``append(module)``.
For ``sceneInterpretation()`` and ``plot()``, interpretation hooks
work on a copy of the input tree. ``PostDraw`` runs after the
plotter succeeds and sees a read-only tree.

The event also exposes ``forward()``, ``backward()`` and
``stop()``. A derivation hook can use ``event.frameDisplay(false)``
to skip the frame refresh during animation or recording. See
:doc:`execution` for lifecycle and scene cache behavior.

``EndEach`` and ``End`` can take a second argument of type
``const HookScene&`` or access the current scene with ``event.scene()``.
A missing scene converts to ``false``. A scene offers
``size()``, ``shapeId(index)`` and edits with ``erase(index)``,
``clear()`` or ``append(otherScene, index)``. Its
``nativeHandle()`` gives a borrowed PlantGL scene pointer. Use
scene and tree views only while the callback is active.

To publish a replacement scene, return a ``HookScene`` or call
``event.replaceScene(scene)``. In ``EndEach`` or ``End``, use
``event.makeScene()`` for a fresh empty scene,
``event.renderScene()`` to interpret the current working tree, or
``event.clearScene()`` to discard the cached scene.

.. _cpp-interpretation-hook-returns:

Commands returned by interpretation hooks
-----------------------------------------

``StartInterpretation`` and ``EndInterpretation`` can return a
``lpy::model::String`` of turtle commands. The first hook's commands
run before the model's interpretation and the second hook's commands
run after it. ``interpret()`` includes these commands in the returned
tree and ``sceneInterpretation()`` draws them in the same order.

.. code-block:: cpp

   lpy::model::String StartInterpretation() {
       return {{"F", {1.0}}};
   }

   lpy::model::String EndInterpretation(DerivationEvent&) {
       return {{"F", {2.0}}};
   }
