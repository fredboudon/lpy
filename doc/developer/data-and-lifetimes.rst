.. _lpy_developer_data_lifetimes:

Data and lifetimes
==================

Trees and module storage
------------------------

``AxialTree`` derives from ``AxialSequence<ParamModule>``. A sequence
stores modules in a deque. Axial navigation traverses the linear sequence
using bracket and module metadata. Each ``ParamModule`` has a
``Module`` base, which retains its ``ModuleClass``, and an optional
type-erased argument block. ``ModuleClassTable`` resolves shared
identities and aliases. The active context supplies local declarations,
alias bindings, and attributes such as scale and inheritance. Keeping a
module preserves its class identity across a context switch. Class
attributes can reflect the currently active context.

.. graphviz::
   :caption: Ownership of a tree and its values. Dashed arrows show a borrowed view.
   :alt: A tree and writable Python handles retain the deque. The deque contains modules, which share a class and argument block. A native block can retain a record and its model library. A borrowed field view depends on the argument storage.

   digraph storage {
     graph [bgcolor="white", rankdir=TB, nodesep=0.35, ranksep=0.35];
     node [shape=box, style=rounded, fontname="Helvetica", fontsize=11, margin="0.10,0.06"];
     edge [fontname="Helvetica", fontsize=9];
     tree [label="AxialTree"];
     handle [label="Python module handle\nor live tree iterator"];
     deque [label="Shared module deque"];
     module [label="ParamModule"];
     cls [label="ModuleClass"];
     block [label="Shared argument block"];
     view [label="Field view"];
     record [label="Native heap record\n(optional)"];
     library [label="Compiled model library"];
     {rank=same; tree; handle;}
     tree -> deque [label="owns"];
     handle -> deque [label="pins"];
     deque -> module [label="contains"];
     module -> cls [label="owns"];
     module -> block [label="owns"];
     view -> block [style=dashed, label="borrows"];
     block -> record [label="retains"];
     record -> library [label="pins"];
   }

There are two copy-on-write boundaries before the backend's own storage.

* An ordinary tree copy shares the deque. A mutable access path through
  ``AxialSequence`` detaches the deque when it has multiple owners.
  In Python, indexed access and live iteration acquire a writable view.
  The first view detaches the deque from any ordinary tree copies and
  pins the resulting block. A tree copied while such a view exists
  receives its own deque. A later structural tree edit detaches from
  that pinned block, so held handles still refer to the old elements.
* A module copy shares the argument block. A writable argument operation
  clones the block when shared. The cloned block retains the representation
  selected by its backend. Python values in copied blocks can continue to
  refer to the same Python objects.

Plain C++ deque iterators and references returned by the tree borrow the
current storage. Treat them as invalid after a tree edit that can detach
or invalidate the deque. A Python iterator constructed from a tree pins
the deque. A Python iterator captured by a pattern owns a copied
suffix, and a native iterator capture retains its remaining tree. Tree
slices create new sequences of module values.

The `sequence implementation`_, `module implementation`_, `class
registry`_, and `Python iterator`_ specify these relationships. The
`core module tests`_, `core module class tests`_, and `binding tests`_
exercise class identity, tree edits with outstanding module views,
and iterator captures that outlive their source.

Python values and resources
---------------------------

Python argument blocks own Boost.Python objects. Copying a block copies
the object references, so changes to a referenced mutable Python object
can be visible through multiple module values. Access and destroy C++
objects carrying Python values while their interpreter is active and
its GIL is held. The C++ execution guard and context activation manage
L-Py state and provide no interpreter lifetime management.

A Python system holds its ``LocalContext`` through a shared pointer.
A successful reload of a compiled model can replace that context, while
a context handle already returned to Python retains the old object.
Python callables keep their globals and copied Python rules retain the
successor templates associated with their compilation. When a function
in the model namespace directly uses ``pproduce``, L-Py attaches a
shared template owner to its ``__lpy_productions__`` attribute. This
lets a saved helper keep those templates when the system goes away.
The system removes its borrowed ``__lsystem__`` binding when it
releases or replaces the context.

See the `Python system`_, `Python compilation`_, `Python memory
tests`_, and `binding tests`_ covering retained contexts, copied rules,
saved helpers, and Python objects held across tree operations.

Native values and the compiled library
--------------------------------------

``NativeArguments`` stores dynamic values, generated typed fields, or
a combination of the two. Eligible trivial scalar records fit inline.
Heap records use ``ParameterRecord<RecordOps>``. A heap record
clones its data through the descriptor before writing when its value is
shared or externally owned. An extracted owning object can alias and
retain the heap record. The raw ``FieldView`` from ``field()``
borrows the native arguments until modification. Other low-level argument
views, including a typed list reference and names view, also borrow
their underlying storage.

Generated descriptors, factories, rule bodies, and destructors can
point into a compiled model library. The owning rule bodies, hook
callbacks, and module factory capture a shared ``CompiledModel``.
Native typed records also keep a library owner. That owner keeps the
descriptor callbacks available through value destruction, including
when a module or extracted object outlives the source model. Argument
materialization preserves the library pin for detached layout metadata.

See the `native argument layout`_, `parameter record`_, `compiled
model`_, and `native source builder`_. The `binding tests`_ cover
object-valued records, move-only fields, and typed modules reinserted
into another tree.

.. _sequence implementation: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/axialsequence.h
.. _module implementation: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/module.h
.. _class registry: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/moduleclass.h
.. _Python iterator: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/python/axialtree_iter.h
.. _core module tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/core/module.cpp
.. _core module class tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/core/moduleclass.cpp
.. _binding tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_cpp_bindings.py
.. _Python system: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/python/lsystem.cpp
.. _Python compilation: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/python/compilation.cpp
.. _Python memory tests: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/test/test_memory.py
.. _native argument layout: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/cpp/nativearguments.h
.. _parameter record: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/core/parameterrecord.h
.. _compiled model: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/cpp/compiled_model.h
.. _native source builder: https://github.com/fredboudon/lpy/blob/3b95ea7f191935dd8fde9fe37d63712b36f22652/src/cpp/cpp/source_builder.cpp
