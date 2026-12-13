# Historical C++ headers

For code using headers such as `<lpy/lsystem.h>`, add `src/deprecated`
to the include path when building from the source tree, or
`<prefix>/include/deprecated` when using installed LPy headers.

The historical headers provide source compatibility through the `LPY`
namespace alias. Recompile C++ clients against the new library.

The public library namespaces are `lpy::core`, `lpy::python`, and
`lpy::cpp`. Include `<lpy/python/lsystem.h>` for `lpy::python::Lsystem`
or `<lpy/cpp/lsystem.h>` for `lpy::cpp::Lsystem`, with
`<prefix>/include` on the include path. Shared types such as
`lpy::core::ModuleClass` are available through the headers in
`<lpy/core/>`.

Use `<lpy/core/axialtree.h>` for generic axial trees,
`<lpy/core/moduleclass.h>` for the shared module registry, and
`<lpy/core/lsysoptions.h>` for options. The C++ pattern types are declared
together in `<lpy/cpp/patternmodule.h>`.
