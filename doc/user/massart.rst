Massart architectural model
###########################

The :download:`Massart example <../../share/tutorial/11 - archimodels/massart.lpy>`
by E. Costes and F. Boudon grows a trunk with horizontal tiers of side
branches and leaves. Open the model in :doc:`editor` and choose **Run**
to see the final structure or **Animate** to see how each tier emerges.
The number of branches and some leaf angles vary between runs.

.. image:: ../_images/massart.png
   :alt: PlantGL view of the Massart architectural model

The modules ``A`` and ``B`` represent the tips of the trunk and lateral
branches. Production adds internodes and leaves as the tips grow.
Interpretation converts internodes to turtle segments and uses the
turtle's predefined leaf surface to draw foliage.

To build the geometry without Studio, run the following from the
directory containing the downloaded model.

.. code-block:: python

   from openalea.lpy import Lsystem

   system = Lsystem("massart.lpy")
   final_tree = system.derive()
   scene = system.sceneInterpretation(final_tree)
   print(len(final_tree), len(scene))
