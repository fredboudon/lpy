Advanced turtle commands
########################

Turtle state and argument types
===============================

Both built-in backends interpret the registered turtle commands. The
backend supplies the argument adapter. Python models can pass compatible
PlantGL objects directly. Native models can pass numbers and, for vector
commands, supported typed values or a model type with coordinate
conversion. A documented command name alone does not establish support
for every argument form in both backends.

Drawing PlantGL shapes
======================

In Python models, ``@g`` (``PglShape``) accepts PlantGL geometry, shapes
and scenes. Use ``surface(name, scale)`` to draw from the turtle's surface
catalog. For example, ``~l`` draws its predefined leaf.

.. code-block:: text

    Axiom: @g(Sphere(radius=3))

To add a named surface to a Python model's turtle, use
``execContext().turtle.setSurface(name, geometry)`` before interpretation.

.. image:: ../_images/leaf.png
   :alt: Predefined turtle leaf

Elasticity and tropism
======================

``Tropism(x, y, z)`` (``@Tp``) sets the direction. Use ``Elasticity(e)``
(``@Ts``) to bend once per drawing step or
``ElasticityPerLengthUnit(k)`` (``@Te``) to bend in proportion to
distance along the trajectory. The turtle accepts coefficients between
0 and 1 for both commands. See :doc:`tropism` for the effect of segment
length and a comparison model.

Section resolution
==================

Use ``SectionResolution(count)`` to set the number of segments around
a circular cross section. The following examples compare a square
cross section with a finer approximation of a circle.

.. code-block:: text

	Axiom: F SectionResolution(4) +F@O(0.5) 	#(Fig. A)

	Axiom: F SectionResolution(60) +F@O(0.5) 	#(Fig. B)

Download :download:`resolution.lpy <../_downloads/resolution.lpy>`

+---------------------------------------+---------------------------------------+
| .. image:: ../_images/resolution1.png | .. image:: ../_images/resolution2.png |
|    :scale: 60%                        |    :scale: 60%                        |
+---------------------------------------+---------------------------------------+

ScreenProjection
=================

After using **@2D** (or **StartScreenProjection**), the following shapes will be drawn on the screen coordinates system (in two dimensions).
The examples below belong to the same axiom, only the camera's orientation is different. It confirms that the shape is in the screen system.

.. code-block:: text

	Axiom: Frame @2DF(0.6)@O(0.2)

Download :download:`screen.lpy <../_downloads/screen.lpy>`

+-------------------------------+-------------------------------+
| .. image:: ../_images/2D1.png | .. image:: ../_images/2D2.png |
|    :scale: 70%                |    :scale: 70%                |
+-------------------------------+-------------------------------+

To switch back to the original coordinates system, **@3D** (or **EndScreenProjection**) can be used.

InterpolateColors
=================

Use ``InterpolateColors(first, second, weight)`` to mix two palette
entries. The first two arguments are material indices, and the optional
weight controls how much of the second material to use.

.. code-block:: text

	Step = 20
	DIncr = 1.0 / Step

	Axiom:
	  d = 0.0
	  for i in range(Step):
	    nproduce InterpolateColors(3, 5, d) F(2.0/Step) 	#(Fig. A)
	    d += DIncr
	  produce ;(2) @O(0.15)

	#Other example

	Step = 4
	DIncr = 1.0 / Step

	Axiom:
	  d = 0.0
	  for i in range(Step):
	    nproduce InterpolateColors(2, 5, d) F(2.0/Step)      #(Fig. B)
	    d += DIncr
	  produce ;(1) @O(0.15)

Download :download:`InterpolateColors.lpy <../_downloads/InterpolateColors.lpy>`

+---------------------------------------------+----------------------------------------------+
| .. image:: ../_images/interpolateColors.png | .. image:: ../_images/interpolateColors2.png | 
|    :scale: 50%                              |    :scale: 50%                               |
+---------------------------------------------+----------------------------------------------+

Advanced rotation primitives
============================

``TurnAround`` (``|``) rotates the heading by 180 degrees around the up
vector, like ``+(180)``.

.. code-block:: text

	Axiom: Frame(2) | Frame(2)

+--------------------------------------+
| .. image:: ../_images/turnAround.png |
+--------------------------------------+

Turtle queries
==============

Query modules store the turtle state at the point where they are
interpreted. The following names and aliases are available.

.. list-table::
   :header-rows: 1

   * - Command
     - Alias
     - Value
   * - ``GetPos``
     - ``?P``
     - Position
   * - ``GetHead``
     - ``?H``
     - Heading
   * - ``GetUp``
     - ``?U``
     - Up vector
   * - ``GetLeft``
     - ``?L``
     - Left vector
   * - ``GetRight``
     - ``?R``
     - Right vector
   * - ``GetFrame``
     - ``?F``
     - Position, heading, up vector and left vector in that order

A vector query such as ``GetPos`` can write one vector field or three
coordinate fields. ``GetFrame`` writes up to four vector fields. In C++
models, provide a coordinate setter for a custom type used as a query
output. In Python models, a mutable list passed as a vector can be
updated in place. Use numeric fields when you need independent values in
the command tree.

For an explicit query pass, call ``system.applyInterpretationRules(tree)``
to obtain commands and then ``system.applyTurtleQueries(commands)`` to
populate them. If your tree already contains turtle commands, pass it
directly to ``applyTurtleQueries``. See the headless example in
:doc:`execution`.

When a production rule uses a turtle query in its pattern, derivation can
run interpretation to populate the query in the working tree before
matching. This allows rules to read values such as the position at a
branch tip. To supply an already populated tree, pass
``previouslyinterpreted=True`` to the four-argument Python ``derive``
overload and include the starting iteration and step count.
