L-Py help card
##############

Predefined symbols
==================

Use this list to look up a registered module name or alias. See
:doc:`turtleBasic` and :doc:`turtleAdvanced` for drawing examples and
argument types. Run ``from openalea.lpy import helpTurtle`` followed by
``print(helpTurtle())`` to query the registration in your installation.

Structure
---------

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``None``
     - Empty module.
   * - ``[``, ``SB``
     - Push the current turtle state onto the branch stack.
   * - ``]``, ``EB``
     - Pop and restore the last saved turtle state.

Rotation
--------

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``Pinpoint``
     - Aim at the world point given by a vector or coordinates.
   * - ``PinpointRel``
     - Aim along an offset given by a vector or coordinates.
   * - ``@R``, ``SetHead``
     - Set the heading and up vectors from vectors or six coordinates.
   * - ``EulerAngles``
     - Set the absolute orientation with azimuth, elevation and roll, in degrees.
   * - ``+``, ``Left``
     - Turn left around the up vector. The optional angle is in degrees.
   * - ``-``, ``Right``
     - Turn right around the up vector. The optional angle is in degrees.
   * - ``^``, ``Up``
     - Pitch up around the left vector. The optional angle is in degrees.
   * - ``&``, ``Down``
     - Pitch down around the left vector. The optional angle is in degrees.
   * - ``/``, ``RollL``
     - Roll left around the heading. The optional angle is in degrees.
   * - ``\``, ``RollR``
     - Roll right around the heading. The optional angle is in degrees.
   * - ``iRollL``
     - Roll left intrinsically around the heading. The optional angle is in degrees.
   * - ``iRollR``
     - Roll right intrinsically around the heading. The optional angle is in degrees.
   * - ``|``, ``TurnAround``
     - Turn 180 degrees around the up vector.
   * - ``@v``, ``RollToVert``
     - Roll until the heading and up directions lie in a vertical plane.
   * - ``@h``, ``RollToHorizontal``
     - Reorient the frame so its heading lies in the horizontal plane.
   * - ``LeftReflection``
     - Reflect the left vector.
   * - ``UpReflection``
     - Reflect the up vector.
   * - ``HeadingReflection``
     - Reflect the heading vector.

Position
--------

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``@M``, ``MoveTo``
     - Move to a world position. Omitted coordinates keep their current values.
   * - ``MoveRel``
     - Move by a vector or coordinate offset.
   * - ``@2D``, ``StartScreenProjection``
     - Switch drawing to screen coordinates.
   * - ``@3D``, ``EndScreenProjection``
     - Switch drawing to world coordinates.

Scale
-----

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``@Dd``, ``DivScale``
     - Divide the current scale by the given factor.
   * - ``@Di``, ``MultScale``
     - Multiply the current scale by the given factor.
   * - ``@D``, ``SetScale``
     - Set the turtle scale.

Primitive
---------

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``F``
     - Draw and move forward. Accepts a length and optional top radius.
   * - ``f``
     - Move forward without drawing. Accepts a length.
   * - ``nF``
     - Trace a path with successive segments. Accepts length, step length, radius and optional radius variation.
   * - ``@Gc``, ``StartGC``
     - Start a generalized cylinder.
   * - ``@Ge``, ``EndGC``
     - Finish and draw the generalized cylinder.
   * - ``{``, ``BP``
     - Start a polygon.
   * - ``}``, ``EP``
     - Finish and draw the polygon. An optional Boolean enables the concavity test.
   * - ``.``, ``PP``
     - Record the current position as a polygon vertex.
   * - ``LineTo``
     - Draw to a world position. Accepts a vector or coordinates and an optional top radius.
   * - ``OLineTo``
     - Like LineTo, with the heading oriented toward the target.
   * - ``LineRel``
     - Draw to a position given as a vector or coordinate offset. Accepts an optional top radius.
   * - ``OLineRel``
     - Like LineRel, with the heading oriented toward the target.
   * - ``@O``, ``Sphere``
     - Draw a sphere. The optional radius defaults to the current width.
   * - ``@B``, ``Box``
     - Draw a box and move forward. Accepts a length and optional top radius.
   * - ``@b``, ``Quad``
     - Draw a quadrangle and move forward. Accepts a length and optional top radius.
   * - ``@o``, ``Circle``
     - Draw a circle. The optional radius defaults to the current width.
   * - ``@L``, ``Label``
     - Draw a text label with an optional size.
   * - ``surface``
     - Draw a named turtle surface, with an optional scale. The built-in catalog includes leaf surface l.
   * - ``~``
     - Draw a named turtle surface, with an optional scale. The built-in catalog includes leaf surface l.
   * - ``@g``, ``PglShape``
     - Draw a PlantGL object in the turtle frame. Geometry can take an optional scale.
   * - ``Frame``
     - Draw the current frame. The red, blue and green arrows show heading, up and left.
   * - ``Arrow``
     - Draw an arrow, with optional size and arrowhead proportions.
   * - ``SetContour``
     - Set the cross-section curve for a generalized cylinder, with optional winding direction.
   * - ``SectionResolution``
     - Set the number of segments used for a round cross section.
   * - ``SetGuide``
     - Trace a 2D or 3D curve. Accepts the curve and tracing length, with optional orientation flags.
   * - ``EndGuide``
     - Stop tracing the active guide.
   * - ``Sweep``
     - Sweep a cross section along a path. Accepts the path, section, length, step length, radius and optional radius variation.
   * - ``PositionOnGuide``
     - Set the position on the active guide.

Width
-----

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``_``, ``IncWidth``
     - Increase the line width, or set it to the supplied value.
   * - ``!``, ``DecWidth``
     - Decrease the line width, or set it to the supplied value.
   * - ``SetWidth``
     - Set the current line width.

Color
-----

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``;``, ``IncColor``
     - Increase the palette index, or select the supplied index.
   * - ``,``, ``DecColor``
     - Decrease the palette index, or select the supplied index.
   * - ``SetColor``
     - Set the material using a palette index, RGB or RGBA channels, or a PlantGL material.
   * - ``InterpolateColors``
     - Interpolate between two palette entries with an optional weight.

Tropism
-------

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``@Ts``, ``Elasticity``
     - Set elasticity per drawing step. Accepts a coefficient from 0 to 1.
   * - ``@Te``, ``ElasticityPerLengthUnit``
     - Set elasticity per unit distance. Accepts a coefficient from 0 to 1.
   * - ``@Tp``, ``Tropism``
     - Set the tropism direction from a vector or coordinates.

Request
-------

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``?P``, ``GetPos``
     - Fill a vector or coordinate fields with the position.
   * - ``?H``, ``GetHead``
     - Fill a vector or coordinate fields with the heading.
   * - ``?U``, ``GetUp``
     - Fill a vector or coordinate fields with the up direction.
   * - ``?L``, ``GetLeft``
     - Fill a vector or coordinate fields with the left direction.
   * - ``?R``, ``GetRight``
     - Fill a vector or coordinate fields with the right direction.
   * - ``?F``, ``GetFrame``
     - Fill vector fields with the position, heading, up and left directions in that order.

Texture
-------

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``TextureBaseColor``
     - Set the base color used for the texture from a palette entry, color channels or a material.
   * - ``InterpolateTextureBaseColors``
     - Interpolate the base color between two palette entries.
   * - ``TextureScale``
     - Scale texture coordinates along both axes. Accepts one scale or two coordinates.
   * - ``TextureUScale``
     - Scale the texture u coordinate.
   * - ``TextureVScale``, ``TextureVCoeff``
     - Scale the texture v coordinate.
   * - ``TextureTranslation``
     - Translate texture coordinates by a vector or two coordinates.
   * - ``TextureRotation``
     - Rotate texture coordinates about an optional center.
   * - ``TextureTransformation``
     - Set texture scale, translation, rotation angle and rotation center.

String Manipulation
-------------------

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``X``, ``MouseIns``
     - Marks the module selected in the viewer. L-Py inserts the marker before the selected module.
   * - ``%``, ``Cut``
     - Cut the remainder of the current branch.
   * - ``new``, ``newmodule``
     - Create a module with the given name.

Pattern Matching
----------------

.. list-table::
   :header-rows: 1

   * - Module and aliases
     - Effect
   * - ``=]``
     - Match a closing branch bracket exactly.
   * - ``*``, ``any``
     - Match any module. The first capture can receive the matched module.
   * - ``x``, ``repexp``, ``all``
     - Repeat a subpattern.
   * - ``or``, ``||``
     - Match an alternative subpattern.
   * - ``?I``, ``GetIterator``
     - Capture an iterator at the current position in the tree.
   * - ``$``, ``GetModule``
     - Capture the current module.

Model controls
==============

:doc:`execution` describes the model hooks ``Start``, ``StartEach``,
``EndEach``, ``End``, ``StartInterpretation``,
``EndInterpretation`` and ``PostDraw``, including accepted arguments and
return values. In Python model code, the following helpers act on the
current simulation.

.. list-table::
   :header-rows: 1

   * - Function
     - Effect
   * - ``Stop()``
     - Request an early stop.
   * - ``forward()``, ``backward()``
     - Set the direction of production.
   * - ``isForward()``
     - Check whether production is forward.
   * - ``getIterationNb()``
     - Read the current iteration number.
   * - ``useGroup(group)``, ``getGroup()``
     - Select or read the active rule group.
   * - ``frameDisplay(enabled)``, ``isFrameDisplayed()``
     - Set or read whether the current frame will be displayed.
   * - ``isAnimationEnabled()``
     - Check whether the simulation is animating.
   * - ``requestSelection(caption)``
     - Request a selection from the viewer before the next derivation step.
   * - ``execContext()``
     - Access the current execution context.

See :doc:`filesyntax` for directives and production, :doc:`rules-and-matching`
for rule patterns, and :ref:`Editor_Python_Shell` for Studio shell objects.

References
==========

- F. Boudon, T. Cokelaer, C. Pradal and C. Godin, *L-Py, an open L-systems framework in Python*, FSPM 2010.
- P. Prusinkiewicz and A. Lindenmayer, *The Algorithmic Beauty of Plants*, Springer-Verlag, 1990.
- P. Prusinkiewicz, *Graphical applications of L-systems*, Proceedings of Graphics Interface '86.
- P. Prusinkiewicz, R. Karwowski, and B. Lane, *The L+C plant modelling language*, in *Functional-Structural Plant Modelling in Crop Production*, Springer, 2007.
