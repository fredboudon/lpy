Tutorial
########

Grow a model in three steps
===========================

Save the following model as ``grow.lpy``. Each derivation step replaces
the apex ``A`` with a drawn segment ``F`` and an older apex. The new
segment's length comes from the current age of the apex, and previously
produced segments carry over to the next string.

.. code-block:: text

   module A(age)

   Axiom: A(1)
   derivation length: 3

   production:
   A(age) --> F(age) A(age + 1)
   endlsystem

Open the file in L-Py Studio and run it to see the three segments.
To inspect the final string without opening a viewer, load the file
from Python in the same directory.

.. code-block:: python

   from openalea.lpy import Lsystem

   system = Lsystem("grow.lpy")
   print(system.derive())
   # F(1)F(2)F(3)A(4)

You can also pass the same model text directly to the Python backend.
The one-step result shows that the new ``A(2)`` is available for the
next step.

.. doctest:: first-model

   >>> from openalea.lpy import Lsystem
   >>> system = Lsystem()
   >>> system.setCode(
   ...     "module A(age)\n"
   ...     "Axiom: A(1)\n"
   ...     "derivation length: 3\n"
   ...     "production:\n"
   ...     "A(age) --> F(age) A(age + 1)\n"
   ...     "endlsystem\n"
   ... )
   >>> print(system.derive(1))
   F(1)A(2)
   >>> print(system.derive())
   F(1)F(2)F(3)A(4)

Introduce branching
===================

In :download:`ex_lsystem3.lpy <../../share/examples/ex_lsystem3.lpy>`,
each ``A`` produces a segment, two lateral branches and another
apex. The brackets restore the turtle position and direction between
branches, so each branch starts at the same attachment point.

.. literalinclude:: ../../share/examples/ex_lsystem3.lpy
   :language: text
   :lines: 2-9

The ``B`` and ``X(d)`` rules in the rest of the model extend the
branches and count down to pruning. They use block bodies with
``produce`` and Python syntax, including the condition ``if d > 0``.
See :doc:`filesyntax` for the model layout and :doc:`turtleBasic` for
the turtle commands.

Architectural models
====================

These examples illustrate architectural types described by Hallé.

Massart
-------

+----------------------------------------+-----------------------------------------+
| .. image:: ../_images/massart.png      | .. image:: ../_images/massart_model.png |
+----------------------------------------+-----------------------------------------+

Download :download:`massart.lpy <../../share/tutorial/11 - archimodels/massart.lpy>`.

Leuwenberg
----------

+----------------------------------------+--------------------------------------------+
| .. image:: ../_images/leuwenberg.png   | .. image:: ../_images/leuwenberg_model.png |
+----------------------------------------+--------------------------------------------+

Download :download:`leuwenberg.lpy <../../share/tutorial/11 - archimodels/leuwenberg.lpy>`.

Schoute
-------

+----------------------------------------+-----------------------------------------+
| .. image:: ../_images/schoute.png      | .. image:: ../_images/schoute_model.png |
+----------------------------------------+-----------------------------------------+

Download :download:`schoute.lpy <../../share/tutorial/11 - archimodels/schoute.lpy>`.

Nozeran
-------

+----------------------------------------+-----------------------------------------+
| .. image:: ../_images/nozeran.png      | .. image:: ../_images/nozeran_model.png |
+----------------------------------------+-----------------------------------------+

Download :download:`nozeran.lpy <../../share/tutorial/11 - archimodels/nozeran.lpy>`.

Cook
----

+----------------------------------------+--------------------------------------+
| .. image:: ../_images/cook.png         | .. image:: ../_images/cook_model.png |
+----------------------------------------+--------------------------------------+

Download :download:`cook.lpy <../../share/tutorial/11 - archimodels/cook.lpy>`.
