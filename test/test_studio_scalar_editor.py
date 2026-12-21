from math import copysign
from sys import float_info

import pytest

from test_studio_backend import studio_app


@pytest.fixture
def scalar_editor(studio_app):
    from openalea.lpy.gui.scalareditor import ScalarEditor

    widget = ScalarEditor(None)
    yield widget
    widget.close()


def enter_value(widget, row, text):
    from openalea.plantgl.gui.qt.QtWidgets import QStyleOptionViewItem

    model = widget.model()
    index = model.index(row, 1)
    delegate = widget.scalarDelegate
    editor = delegate.createEditor(widget, QStyleOptionViewItem(), index)
    delegate.setEditorData(editor, index)
    editor.setText(text)
    delegate.setModelData(editor, model, index)
    editor.deleteLater()


def test_runtime_editor_has_fixed_rows_and_edits_exact_values(scalar_editor):
    from openalea.lpy.lsysparameters.scalar import (
        BoolScalar, CategoryScalar, FloatScalar, IntegerScalar, StringScalar,
    )
    from openalea.plantgl.gui.qt.QtCore import Qt
    from openalea.plantgl.gui.qt.QtWidgets import QTreeView

    widget = scalar_editor
    widget.setDragDropMode(QTreeView.InternalMove)
    minimum, maximum = -(2**63), 2**64 - 1
    category = CategoryScalar("Saplings")
    signed = IntegerScalar("signed", 0, minimum, 2**63 - 1)
    unsigned = IntegerScalar("unsigned", 0, 0, maximum)
    real = FloatScalar("height", 0., -float_info.max, float_info.max)
    label = StringScalar("name", "")
    flag = BoolScalar("enabled", False)
    values = [category, signed, unsigned, real, label, flag]
    widget.setRuntimeMode(True)
    widget.setScalars(values)

    model = widget.model()
    assert widget.dragDropMode() == QTreeView.NoDragDrop
    assert widget.isFirstColumnSpanned(0, widget.rootIndex())
    for i in range(len(values)):
        assert not model.item(i, 0).isEditable()
    assert not model.item(5, 1).isEditable()  # A separate checkbox edits this value.

    changed = []
    items = []
    widget.valueChanged.connect(lambda: changed.append(True))
    widget.itemValueChanged.connect(items.append)
    enter_value(widget, 1, str(minimum))
    enter_value(widget, 2, str(maximum))
    enter_value(widget, 3, "1.2345678901234567e-210")
    enter_value(widget, 4, "Frêne 苗 🌱\x00\nLigne 2")
    model.item(5, 1).setCheckState(Qt.Checked)
    assert [scalar.value for scalar in values[1:]] == [
        minimum, maximum, 1.2345678901234567e-210, "Frêne 苗 🌱\x00\nLigne 2", True,
    ]
    assert len(changed) == 5
    assert items == values[1:]

    widget.moveItem(0, 4)
    assert widget.getScalars()[0] is category
    widget.setRuntimeMode(False)
    assert widget.dragDropMode() == QTreeView.InternalMove
    assert widget.model().item(1, 0).isEditable()


def test_runtime_editor_rejects_out_of_range_values_and_preserves_signed_zero(scalar_editor):
    from openalea.lpy.lsysparameters.scalar import FloatScalar, IntegerScalar

    widget = scalar_editor
    integer = IntegerScalar("seeds", 3, 0, 100)
    real = FloatScalar("offset", 0., -1., 1.)
    widget.setRuntimeMode(True)
    widget.setScalars([integer, real])
    errors = []
    changes = []
    widget.editRejected.connect(errors.append)
    widget.valueChanged.connect(lambda: changes.append(True))
    enter_value(widget, 0, "101")
    enter_value(widget, 0, "1.2")
    enter_value(widget, 1, "nan")
    enter_value(widget, 1, "1e500")
    assert len(errors) == 4
    assert errors[0].startswith("seeds:")
    assert errors[-1].startswith("offset:")
    assert integer.value == 3 and real.value == 0.
    assert changes == []
    enter_value(widget, 1, "-0")
    assert copysign(1, real.value) == -1
    assert len(changes) == 1


def test_runtime_editor_displays_the_normalized_or_rejected_value(scalar_editor):
    from openalea.lpy.lsysparameters.scalar import BoolScalar, FloatScalar
    from openalea.plantgl.gui.qt.QtCore import Qt

    widget = scalar_editor
    real = FloatScalar("length", 1., 0., 10.)
    flag = BoolScalar("enabled", False)
    widget.setRuntimeMode(True)
    widget.setScalars([real, flag])
    changes = []
    calls = []

    def validate(scalar):
        calls.append(scalar.name)
        scalar.value = False if scalar.isBool() else round(scalar.value, 1)

    widget.itemValueChanged.connect(validate)
    widget.valueChanged.connect(lambda: changes.append(True))
    enter_value(widget, 0, "2.345")
    widget.model().item(1, 1).setCheckState(Qt.Checked)
    assert real.value == 2.3
    assert widget.model().item(0, 1).text() == "2.3"
    assert not flag.value
    assert widget.model().item(1, 1).checkState() == Qt.Unchecked
    assert calls == ["length", "enabled"]
    assert len(changes) == 1


def test_runtime_editor_can_replace_rows_during_value_validation(scalar_editor):
    from openalea.lpy.lsysparameters.scalar import IntegerScalar

    widget = scalar_editor
    first = IntegerScalar("first", 1)
    second = IntegerScalar("second", 2)
    widget.setRuntimeMode(True)
    widget.setScalars([first])
    widget.itemValueChanged.connect(lambda _: widget.setScalars([second]))
    enter_value(widget, 0, "3")
    assert widget.model().item(0, 1).text() == "2"
    assert widget.getScalars() == [second]


def test_runtime_editor_commits_from_the_view_keyboard(scalar_editor, studio_app):
    from openalea.lpy.lsysparameters.scalar import BoolScalar, IntegerScalar
    from openalea.plantgl.gui.qt.QtCore import Qt
    from openalea.plantgl.gui.qt.QtTest import QTest
    from openalea.plantgl.gui.qt.QtWidgets import QLineEdit

    widget = scalar_editor
    quantity = IntegerScalar("seeds", 1, 0, 2**64 - 1)
    enabled = BoolScalar("enabled", False)
    widget.setRuntimeMode(True)
    widget.setScalars([quantity, enabled])
    widget.show()
    studio_app.processEvents()
    model = widget.model()
    index = model.index(0, 1)
    widget.setCurrentIndex(index)
    widget.edit(index)
    control = widget.findChild(QLineEdit)
    assert control is not None
    QTest.keyClicks(control, str(2**64 - 1))
    assert control.text() == str(2**64 - 1)
    QTest.keyClick(control, Qt.Key_Return)
    studio_app.processEvents()
    assert quantity.value == 2**64 - 1

    widget.setCurrentIndex(model.index(1, 1))
    QTest.keyClick(widget, Qt.Key_Space)
    assert enabled.value is True
