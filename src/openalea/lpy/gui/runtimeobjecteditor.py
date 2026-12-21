"""Edit the PlantGL values of a compiled document on the Qt thread."""

from openalea.plantgl import all as pgl
from openalea.plantgl.gui.qt.QtCore import Qt, Signal
from openalea.plantgl.gui.qt.QtWidgets import (
    QDialog, QDialogButtonBox, QFileDialog, QHBoxLayout, QPushButton, QTreeWidget,
    QTreeWidgetItem, QVBoxLayout, QWidget,
)

from openalea.lpy.lsysparameters.native import read_graphic_object
from .objectmanagers import get_managers


_KIND_LABELS = {
    "appearance": "Appearance",
    "curve2d": "Curve",
    "function": "Function",
    "geometry": "Geometry",
}


class RuntimeObjectEditor(QWidget):
    valueChanged = Signal(str, object)
    editRejected = Signal(str)

    def __init__(self, parent):
        super().__init__(parent)
        self.parameters = {}
        self.revision = 0

        self.tree = QTreeWidget(self)
        self.tree.setHeaderLabels(("Graphical parameter", "Type", "Value"))
        self.tree.setAlternatingRowColors(True)
        self.tree.itemSelectionChanged.connect(self.updateActions)
        self.tree.itemDoubleClicked.connect(lambda _item, _column: self.editSelected())

        self.editButton = QPushButton("Edit…", self)
        self.importButton = QPushButton("Import JSON…", self)
        self.clearButton = QPushButton("Clear", self)
        self.editButton.clicked.connect(self.editSelected)
        self.importButton.clicked.connect(self.importSelected)
        self.clearButton.clicked.connect(self.clearSelected)

        buttons = QHBoxLayout()
        for button in (self.editButton, self.importButton, self.clearButton):
            buttons.addWidget(button)
        buttons.addStretch()

        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.addWidget(self.tree)
        layout.addLayout(buttons)
        self.setParameters({})

    def setParameters(self, parameters):
        selected = self.selectedParameter()
        self.parameters = parameters
        self.revision += 1
        self.tree.clear()
        groups = {}
        for name, (category, kind, value) in parameters.items():
            group = groups.get(category)
            if group is None:
                group = QTreeWidgetItem(self.tree, [category])
                group.setFirstColumnSpanned(True)
                group.setFlags(group.flags() & ~Qt.ItemIsSelectable)
                groups[category] = group
            description = type(value).__name__ if value is not None else "Unset"
            item = QTreeWidgetItem(group, (name, _KIND_LABELS[kind], description))
            item.setData(0, Qt.UserRole, name)
            if selected == name:
                self.tree.setCurrentItem(item)
        self.tree.expandAll()
        self.setVisible(bool(parameters))
        self.updateActions()

    def selectedParameter(self):
        item = self.tree.currentItem()
        return item.data(0, Qt.UserRole) if item is not None else None

    def updateActions(self):
        name = self.selectedParameter()
        value = self.parameters.get(name)
        self.editButton.setEnabled(value is not None and self.editorKind(value[1], value[2]) is not None)
        self.importButton.setEnabled(value is not None)
        self.clearButton.setEnabled(value is not None and value[2] is not None)

    @staticmethod
    def editorKind(kind, value):
        if kind == "appearance":
            return "Material" if value is None or isinstance(value, pgl.Material) else None
        if kind == "curve2d":
            return "Curve2D"
        if kind == "function":
            return "Function"
        if value is None or isinstance(value, pgl.NurbsPatch):
            return "NurbsPatch"
        return None

    def publish(self, name, revision, value):
        # A modal editor can process tab switches or a reload before it closes.
        if self.isEnabled() and revision == self.revision and name in self.parameters:
            self.valueChanged.emit(name, value)

    def clearSelected(self):
        name = self.selectedParameter()
        if name in self.parameters:
            self.publish(name, self.revision, None)

    def importSelected(self):
        name = self.selectedParameter()
        if not self.isEnabled() or name not in self.parameters:
            return
        revision = self.revision
        _, kind, _ = self.parameters[name]
        filename, _ = QFileDialog.getOpenFileName(self, "Import a PlantGL object", "", "PlantGL JSON (*.json)")
        if not filename:
            return
        try:
            self.publish(name, revision, read_graphic_object(filename, kind))
        except (OSError, ValueError, TypeError, RuntimeError) as error:
            self.editRejected.emit(str(error))

    def editSelected(self):
        name = self.selectedParameter()
        if not self.isEnabled() or name not in self.parameters:
            return
        revision = self.revision
        _, kind, value = self.parameters[name]
        editor_kind = self.editorKind(kind, value)
        if editor_kind is None:
            return
        try:
            result = self.editObject(name, editor_kind, value)
            if result is not None:
                self.publish(name, revision, result)
        except (AttributeError, OSError, ValueError, TypeError, RuntimeError) as error:
            self.editRejected.emit(str(error))

    def editObject(self, name, editor_kind, value):
        if editor_kind == "Material":
            from openalea.plantgl.gui import _pglgui

            material = pgl.Material() if value is None else value.deepcopy()
            if _pglgui.editMaterialInDialog(material) == QDialog.Accepted:
                return material
            return None

        manager = get_managers().get(editor_kind)
        if manager is None:
            raise RuntimeError(f"The {editor_kind} editor is unavailable. You can import the object as JSON.")
        dialog = QDialog(self)
        dialog.setWindowTitle(f"{editor_kind} — {name}")
        editor = manager.getEditor(dialog)
        if editor is None:
            dialog.deleteLater()
            raise RuntimeError(f"The {editor_kind} editor is unavailable. You can import the object as JSON.")
        try:
            manager.setObjectToEditor(editor, manager.createDefaultObject() if value is None else value)
            buttons = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel, parent=dialog)
            buttons.accepted.connect(dialog.accept)
            buttons.rejected.connect(dialog.reject)
            layout = QVBoxLayout(dialog)
            layout.addWidget(editor)
            layout.addWidget(buttons)
            if dialog.exec_() == QDialog.Accepted:
                return manager.retrieveObjectFromEditor(editor)
            return None
        finally:
            dialog.deleteLater()
