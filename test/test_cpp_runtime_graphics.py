"""Graphical runtime values cross the generated model ABI as host snapshots."""

import gc

import pytest

from openalea import lpy
from openalea.plantgl import all as pgl


SOURCE = """
LPY_PARAMETER(lpy::model::Appearance, paint, lpy::model::Appearance{});
LPY_PARAMETER(lpy::model::Geometry, mesh, lpy::model::Geometry{});
LPY_PARAMETER(lpy::model::Curve2D, contour, lpy::model::Curve2D{});
LPY_PARAMETER(lpy::model::Function, width, lpy::model::Function{});
LPY_PARAMETER(int, zcount, 1);
module Bud, Dimensions, Stored(lpy::model::Geometry shape)
Axiom: Bud
production:
Bud:
    if (mesh) {
        nproduce Stored(mesh)
    }
    produce Dimensions(contour ? contour.getPointAt(0.5)[1] : 0., width ? width(0.5) : 0.)
interpretation:
Stored(shape) --> SetColor(paint) @g(shape.as<lpy::model::Geometry>())
Dimensions(x,y) --> SetContour(contour) nF(1.,0.5,1.,width)
"""

KINDS = {"paint": "appearance", "mesh": "geometry", "contour": "curve2d", "width": "function"}


def objects():
    return {
        "paint": pgl.Material(pgl.Color3(24, 123, 61), 1.0),
        "mesh": pgl.Sphere(0.25),
        "contour": pgl.Polyline2D([(0., 0.), (1., 1.), (1., 0.), (0., 0.)]),
        "width": pgl.Polyline2D([(0., 1.), (1., 3.)]),
    }


@pytest.fixture(scope="module")
def compilation():
    job = lpy.CppCompilation(SOURCE, "runtime_graphics.lcpp")
    job.compile()
    return job


def test_graphical_loads_and_round_trip(compilation):
    blank = compilation.load()
    initial = blank.runtimeParameters()
    for name, kind in KINDS.items():
        assert initial[name] == {"type": kind, "default": None, "value": None}
    system = compilation.load(objects())
    assert system.derive(1)[1].args == pytest.approx([0.5, 2.])
    assert blank.derive(1)[0].args == [0., 0.]
    other = compilation.load(system.runtimeParameterValues())
    system.setRuntimeParameters(dict.fromkeys(KINDS))
    assert system.runtimeParameters() == initial
    assert other.derive(1)[1].args == pytest.approx([0.5, 2.])


def test_snapshot_isolation_and_render_after_unload(compilation):
    overrides = objects()
    system = compilation.load(overrides)
    overrides["mesh"].radius = 3.
    overrides["width"].pointList[1] = (1., 9.)
    system.runtimeParameter("paint").ambient = pgl.Color3(1, 2, 3)
    system.runtimeParameters()["width"]["value"].pointList[1] = (1., 8.)
    tree = system.derive(1)
    assert tree[1].args == pytest.approx([0.5, 2.])
    assert tree[0].args[0].radius == pytest.approx(.25)
    commands = system.interpret(tree)
    commands[0].args[0].ambient = pgl.Color3(100, 100, 100)
    commands[1].args[0].radius = 7.
    scene = system.sceneInterpretation(tree)
    assert len(scene) == 3
    assert tuple(scene[0].appearance.ambient) == (24, 123, 61)
    scene[0].appearance.ambient = pgl.Color3(9, 8, 7)
    assert tuple(system.runtimeParameter("paint").ambient) == (24, 123, 61)
    system.setRuntimeParameters({"paint": pgl.Material(), "mesh": pgl.Sphere(2.)})
    system.clear()
    del system, tree, overrides
    gc.collect()
    assert tuple(scene[0].appearance.ambient) == (9, 8, 7)
    assert commands[1].args[0].radius == pytest.approx(.25)
    retained = lpy.LsystemCpp().sceneInterpretation(commands)
    assert len(retained) == 3
    assert tuple(retained[0].appearance.ambient) == (24, 123, 61)


@pytest.mark.parametrize("invalid", [
    {"mesh": pgl.Material()}, {"paint": pgl.Sphere()}, {"contour": pgl.Sphere()},
    {"width": pgl.Polyline2D([(0., 1.), (1., 2.), (0.25, 3.)])},
    {"width": 1.}, {"mesh": "Sphere"}, {"zcount": None}, {"zcount": 1 << 40},
])
def test_mixed_update_is_atomic(compilation, invalid):
    system = compilation.load(objects())
    with pytest.raises((ValueError, RuntimeError, TypeError, OverflowError)):
        system.setRuntimeParameters({"mesh": pgl.Sphere(4.), "zcount": 7, **invalid})
    assert system.runtimeParameter("mesh").radius == pytest.approx(.25)
    assert system.runtimeParameter("zcount") == 1
    assert system.derive(1)[1].args == pytest.approx([0.5, 2.])


@pytest.mark.parametrize("curve_type", [pgl.BezierCurve2D, pgl.NurbsCurve2D])
def test_function_quantisation_independent_of_display_stride(compilation, curve_type):
    curve = curve_type([(0., 1., 1.), (.25, 1.5, 1.), (.75, 2.5, 1.), (1., 3., 1.)])
    curve.stride = 2 ** 32 - 1
    system = compilation.load({"width": curve})
    assert system.derive(1)[0].args == pytest.approx([0., 2.])
