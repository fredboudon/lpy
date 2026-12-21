"""Worker-safe compilation and host-side installation of a native model."""

from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import shlex
import time

import pytest

from openalea import lpy


def test_compilation_defers_library_loading_and_owns_typed_results(tmp_path):
    marker = tmp_path / "loaded"
    filename = str(tmp_path / "modèle.lcpp")
    source = f'''%language: cpp
#include <fstream>
const bool loaded = bool(std::ofstream(R"({marker.as_posix()})") << "ok");
int counter = 0;
module PreparedSeed(std::string label, int size)
Axiom: PreparedSeed("seed", 7)
production:
PreparedSeed(label, size):
    produce PreparedSeed(label, size + (++counter))
'''
    job = lpy.CppCompilation(source, filename)
    with pytest.raises(RuntimeError, match="No prepared"):
        job.load()
    with ThreadPoolExecutor(1) as pool:
        pool.submit(job.compile).result(timeout=60)
        assert not marker.exists()
        assert lpy.ModuleClassTable.get().find("PreparedSeed") is None
        with pytest.raises(RuntimeError, match="already started"):
            job.compile()
        system = job.load()
        assert isinstance(system, lpy.LsystemCpp)
        assert system.filename == filename
        assert marker.read_text() == "ok"
        with pytest.raises(RuntimeError, match="constructing thread"):
            pool.submit(job.load).result(timeout=3)
        second = job.load()
        assert second.derive(1)[0].args == ["seed", 8]
        assert second.derive(1)[0].args == ["seed", 9]
        candidate = lpy.CppCompilation(source, filename)
        if job.canTrackDependencies():
            assert pool.submit(job.isCurrent, candidate).result(timeout=30)
        candidate.cancel()
        assert not job.isCurrent(candidate)
    tree = system.derive(1)
    del job, system, second
    assert tree[0].args == ["seed", 8]


def test_compilation_reports_diagnostics_and_rejects_cancelled_jobs():
    with pytest.raises(ValueError, match="declares language 'python'"):
        lpy.LsystemCpp().setCode("%language: python\nAxiom: F\n")
    invalid = lpy.CppCompilation("Axiom: F(no_such_variable)\n", "modèle.lcpp")
    with pytest.raises(RuntimeError, match="modèle.lcpp.*compilation failed"):
        invalid.compile()
    assert not invalid.isCurrent()
    with pytest.raises(RuntimeError, match="No prepared"):
        invalid.load()
    cancelled = lpy.CppCompilation("Axiom: F\n", "")
    cancelled.cancel()
    with pytest.raises(RuntimeError, match="cancelled"):
        cancelled.compile()
    with pytest.raises(RuntimeError, match="cancelled"):
        cancelled.load()


@pytest.mark.skipif(os.name == "nt", reason="Uses a POSIX compiler wrapper")
def test_invalid_utf8_compiler_output_still_raises_runtime_error(tmp_path, monkeypatch):
    compiler = tmp_path / "compiler"
    compiler.write_text("#!/bin/sh\nprintf 'diagnostic: invalid byte \\377\\n' >&2\nexit 1\n")
    compiler.chmod(0o700)
    monkeypatch.setenv("CXX", str(compiler))
    job = lpy.CppCompilation("Axiom: F\n", "modèle.lcpp")
    with pytest.raises(RuntimeError, match="C\\+\\+ compilation failed") as error:
        job.compile()
    assert "modèle.lcpp" in str(error.value)
    assert "diagnostic: invalid byte" in str(error.value)


@pytest.mark.skipif(os.name == "nt", reason="Uses a POSIX compiler wrapper")
def test_compile_releases_gil_and_cancellation_removes_temporary_build(tmp_path, monkeypatch):
    marker = tmp_path / "started"
    compiler = tmp_path / "waiting compiler"
    compiler.write_text(f"#!/bin/sh\npwd > {shlex.quote(str(marker))}\nexec sleep 12\n")
    compiler.chmod(0o700)
    monkeypatch.setenv("CXX", str(compiler))
    job = lpy.CppCompilation("Axiom: F\n", "")
    with ThreadPoolExecutor(1) as pool:
        result = pool.submit(job.compile)
        deadline = time.monotonic() + 5
        while not marker.exists() and not result.done() and time.monotonic() < deadline:
            time.sleep(0.01)
        assert marker.exists() and not result.done()
        job.cancel()
        with pytest.raises(RuntimeError, match="cancelled"):
            result.result(timeout=3)
    assert not Path(marker.read_text().strip()).exists()
    assert not job.isCurrent()


@pytest.mark.skipif(os.name == "nt", reason="Uses a POSIX compiler wrapper")
def test_dependency_check_follows_snapshot_compiler_and_transitive_headers(tmp_path, monkeypatch):
    compiler = tmp_path / "compiler"
    command = shlex.quote(os.environ.get("CXX") or "c++")
    compiler.write_text(f'#!/bin/sh\nexec {command} "$@"\n')
    compiler.chmod(0o700)
    header = tmp_path / "valeur incluse.h"
    header.write_text("#define INITIAL 12\n")
    (tmp_path / "outer.h").write_text('#include "valeur incluse.h"\n')
    source = '#include "outer.h"\nAxiom: F(INITIAL)\n'
    monkeypatch.chdir(tmp_path)
    monkeypatch.setenv("CPATH", str(tmp_path))
    monkeypatch.setenv("CXX", "./compiler")
    job = lpy.CppCompilation(source, "")
    monkeypatch.chdir(tmp_path.parent)
    monkeypatch.setenv("CXX", "missing-compiler")
    monkeypatch.delenv("CPATH")
    job.compile()
    assert job.load().axiom[0].args == [12]
    assert job.canTrackDependencies() and not job.isCurrent()
    monkeypatch.chdir(tmp_path)
    monkeypatch.setenv("CXX", "./compiler")
    monkeypatch.setenv("CPATH", str(tmp_path))
    assert job.isCurrent()
    assert not job.isCurrent(lpy.CppCompilation(source, "other.lcpp"))
    previous = header.stat()
    header.write_text("#define INITIAL 13\n")
    os.utime(header, ns=(previous.st_atime_ns, previous.st_mtime_ns))
    assert not job.isCurrent()
    header.write_text("#define INITIAL 12\n")
    assert job.isCurrent()
    compiler.write_text("#!/bin/sh\nexit 1\n")
    assert not job.isCurrent()


def test_dependency_check_notices_has_include_without_including_the_header(tmp_path):
    header = tmp_path / "optional.h"
    source = f'''#if __has_include("{header.as_posix()}")
#define INITIAL 7
#else
#define INITIAL 3
#endif
Axiom: F(INITIAL)
'''
    job = lpy.CppCompilation(source, "")
    with ThreadPoolExecutor(1) as pool:
        pool.submit(job.compile).result(timeout=60)
        assert job.load().axiom[0].args == [3]
        candidate = lpy.CppCompilation(source, "")
        assert pool.submit(job.isCurrent, candidate).result(timeout=30)
        header.touch()
        assert not pool.submit(job.isCurrent, candidate).result(timeout=30)
        pool.submit(candidate.compile).result(timeout=60)
        assert candidate.load().axiom[0].args == [7]


@pytest.mark.skipif(os.name == "nt", reason="Uses a POSIX compiler wrapper")
def test_compiled_library_matches_preprocessed_snapshot_even_if_header_changes(tmp_path, monkeypatch):
    header = tmp_path / "changing.h"
    header.write_text("#define INITIAL 12\n")
    compiler = tmp_path / "compiler"
    command = shlex.quote(os.environ.get("CXX") or "c++")
    compiler.write_text(
        '#!/bin/sh\n'
        'for arg in "$@"; do\n'
        f'  if [ "$arg" = "-E" ]; then exec {command} "$@"; fi\n'
        'done\n'
        f"printf '#define INITIAL 13\\n' > {shlex.quote(str(header))}\n"
        f'exec {command} "$@"\n'
    )
    compiler.chmod(0o700)
    monkeypatch.setenv("CXX", str(compiler))
    source = f'#include "{header.as_posix()}"\nAxiom: F(INITIAL)\n'
    job = lpy.CppCompilation(source, "")
    job.compile()
    # The header changed after preprocessing but the library still uses the
    # value in the hashed snapshot. A subsequent request must recompile.
    assert header.read_text() == "#define INITIAL 13\n"
    assert job.load().axiom[0].args == [12]
    assert job.canTrackDependencies()
    assert not job.isCurrent()
    fresh = lpy.CppCompilation(source, "")
    fresh.compile()
    assert fresh.load().axiom[0].args == [13]
    assert fresh.isCurrent()


@pytest.mark.skipif(os.name == "nt", reason="Uses a POSIX compiler wrapper")
def test_compiler_replaced_during_build_is_not_cacheable(tmp_path, monkeypatch):
    compiler = tmp_path / "compiler"
    command = shlex.quote(os.environ.get("CXX") or "c++")
    replacement = tmp_path / "replacement"
    replacement.write_text(f'#!/bin/sh\nexec {command} "$@"\n')
    replacement.chmod(0o700)
    compiler.write_text(
        '#!/bin/sh\n'
        'for arg in "$@"; do\n'
        f'  if [ "$arg" = "-E" ]; then exec {command} "$@"; fi\n'
        'done\n'
        f'mv {shlex.quote(str(replacement))} {shlex.quote(str(compiler))}\n'
        f'exec {command} "$@"\n'
    )
    compiler.chmod(0o700)
    monkeypatch.setenv("CXX", str(compiler))
    job = lpy.CppCompilation("Axiom: F(4)\n", "")
    job.compile()
    assert job.load().axiom[0].args == [4]
    assert not job.canTrackDependencies()
    assert not job.isCurrent()
