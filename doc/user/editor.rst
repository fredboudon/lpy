L-Py Studio
###########

L-Py Studio is the Qt editor and simulator for Python-backed L-Py models.
Start it with ``lpy`` from the environment where L-Py is installed. Studio
uses ``openalea.lpy.Lsystem`` for its simulations. To run a C++ model, see
:doc:`python-usage`.

.. _Editor_First_Look:

Open and run a model
====================

Open a Python model with **File → Open** or start one with **File → New**.
The :download:`branching example <../_downloads/branching.lpy>` defines a
short axiom that you can run without changing any settings. Click **Run**
on the toolbar. Studio derives from the axiom and shows the resulting
scene in the PlantGL viewer.

For a model with production rules, choose **Animate** to view successive
frames. **Rewind** returns to the axiom. Once the model is at step zero,
**Step** advances one derivation at a time. If the code changed or the run
reached its last step, **Step** first reinitialises the simulation.
**Step Interpretation** displays the construction of the scene from the
current tree.

Use the **Configuration** dock for model options and animation settings.
See :doc:`execution` for option scope and the difference between
derivation and interpretation. The :doc:`massart` example exercises both.

.. _Editor_PlantGL:

PlantGL viewer
==============

The viewer displays the geometry produced by interpretation. Drag with
the left button to rotate the scene, use the wheel to zoom, and drag with
the right button to pan.

.. _Editor_Color_Map:

Color Map
=========

The **Color Map** dock shows the turtle's material palette. Double-click a
material to edit its appearance. In a model, ``SetColor(index)`` selects
a palette entry, and ``;`` or ``,`` increment or decrement the selected
index. The palette is part of the model's Studio parameters and is saved
with the model.

.. _Editor_Scalar_Parameters:

Scalar Parameters
=================

Use **Scalar Parameters** to edit model inputs while experimenting with
the simulation. Right-click in the dock and select **New Integer**,
**New Float**, or **New Boolean**. Numeric parameters have a name, value,
and bounds. Boolean values use a checkbox. **New Category** adds a heading
to organise related controls.

Try a **New Float** named ``branch_length`` with a value of 2 and a range
of 0.1 to 5. Enter the following model, then click **Run**.

.. code-block:: text

    module Bud
    Axiom: F(1)[+(30)Bud][-(30)Bud]
    interpretation:
    Bud --> F(branch_length)
    endlsystem

Edit the value and run again to compare branch lengths. Enable
**L-systems → Auto-Run** to rerun when a Studio parameter changes.
Saving the model writes the scalar's initialisation into the ``.lpy``
file, where a standalone Python script can load it with the model.
See :doc:`python-usage` for programmatic overrides.

.. _Editor_Custom_Curves:

Curves and other graphical parameters
=====================================

Show an object panel such as **Panel 1** from the toolbar's context menu.
Right-click in that panel and choose **New item → Curve2D → BezierCurve**.
Select the curve and give it a name. The model can refer to the current
object using that name. Double-click the curve to open its editor, move
the control points, and apply the changes. See :ref:`turtle guides <SetGuide>` for using a
curve as a turtle guide.

.. _Editor_Debugger:

Debugger
========

Use **Debug** to inspect production in one derivation step. On an edited
or initial model, debugging begins at the axiom. On an active simulation,
it begins at the current tree, or starts again at the axiom after the
last step.

.. code-block:: text

    module Bud(age)
    Axiom: Bud(0)
    derivation length: 4

    production:
    Bud(age):
        if age % 2:
            produce F(2)[+(30)F(2)] Bud(age + 1)
        else:
            produce F(2)[-(30)F(2)] Bud(age + 1)

The **Debugger** dock shows the input tree, the output being built, and
the current rule and its captured arguments. For this model, the first
rule application captures ``age = 0`` and produces the branch with
``-(30)``. Use **Next** to advance or **Continue** to run to the next
breakpoint or the end of the step. Click the editor gutter next to a
rule to toggle a breakpoint.

.. _Editor_Profiler:

Profiler
========

Use **Profile** to inspect time spent in Python code during a run. The
profiling mode controls whether the run animates, draws its final scene,
or measures derivation alone. The result lists functions and rules with
call counts, time, and source locations. Compare the same mode across
runs when assessing changes.

.. _Editor_Python_Shell:

Python Shell
============

The **Python Shell** dock exposes ``lstring``, the last computed tree of
the current simulation, and ``lsystem``, the current Python L-system.
``window`` refers to Studio's main window. After running the scalar
example, enter ``lsystem.context()["branch_length"]`` to see the current
length. ``lstring`` still contains ``Bud`` modules because the example
uses an interpretation rule to draw them.

.. code-block:: python

    [(module.name, module.args) for module in lstring]
    commands = lsystem.interpret(lstring)

See :doc:`helpcard` for turtle commands and :doc:`python-usage` for
scripts using the same API.
