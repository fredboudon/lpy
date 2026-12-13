Build and verify the documentation
==================================

Use a clean output directory. Sphinx reads the version from the checkout.
The examples and autodoc use the Python package on the import path, which
may come from a different revision. Follow :doc:`/user/installing` to
install this checkout in a development environment before testing. The
Read the Docs environment in ``doc/environment.yml`` supplies a packaged
L-Py for publication. For local checks, add its documentation dependencies
to the development environment and keep the checkout's package active.

Run these commands at the repository root with Graphviz ``dot`` and
Doxygen on ``PATH``. The example uses a POSIX shell.

.. code-block:: sh

   python -c "import openalea.lpy as p, openalea.lpy.__lpy_kernel__ as k; print(p.__file__, k.__file__)"
   out=$(mktemp -d)
   python -m sphinx -E -a -n -W --keep-going -t local_api -b html doc "$out/html"
   python doc/check_site.py "$out/html"
   python -m sphinx -E -W -b doctest doc "$out/doctest"
   python -m sphinx -b linkcheck doc "$out/links"

Omit ``-t local_api`` to check the publication layout. The tag displays
an autodoc example for the Python iterator. Hand-written Python signatures
keep overloads readable when Boost.Python exposes generic argument names.
The site check resolves their indexed names against the imported package.
Run the model tests as well to check argument types and return values.

Sphinx renders the inline DOT diagrams as SVG. Doxygen reads only the
headers in ``doc/api/cpp/Doxyfile`` and writes XML under the build's
doctree directory. Breathe selects individual overloads for the C++ pages.
When adding an entry, check its installed header first, then verify the
rendered signature and a link to it from the relevant guide.

The HTML and doctest checks run offline with dependencies installed.
External link checks need network access. Inspect redirects and rate limits
in ``output.json`` before treating a failed request as a missing source.
For a source link pinned to a Git commit, ``git cat-file -e SHA:path``
also checks the target in a local clone.
