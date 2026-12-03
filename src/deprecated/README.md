# Historical C++ headers

For code using headers such as `<lpy/lsystem.h>`, add `src/deprecated`
to the include path when building from the source tree, or
`<prefix>/include/deprecated` when using installed LPy headers.

The headers forward to the Python interface. New code can include the
backend directly, for example `<lpy/python/lsystem.h>` or
`<lpy/cpp/lsystem.h>` from `<prefix>/include`.
