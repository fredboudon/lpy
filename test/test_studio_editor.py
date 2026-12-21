from types import SimpleNamespace

import pytest


@pytest.fixture
def editor(monkeypatch):
    monkeypatch.setenv("QT_QPA_PLATFORM", "offscreen")
    widgets = pytest.importorskip("openalea.plantgl.gui.qt.QtWidgets")
    from openalea.lpy.gui.lpycodeeditor import LpyCodeEditor, Margin

    app = widgets.QApplication.instance() or widgets.QApplication([])
    widget = LpyCodeEditor(None)
    widget.sidebar = Margin(widget, widget)
    yield widget
    widget.close()
    app.processEvents()


def document_state(mode, code):
    return SimpleNamespace(
        backend=SimpleNamespace(editor_mode=mode),
        code=code,
        cursor=None,
        textdocument=None,
    )


def test_tabs_restore_their_editing_mode_and_utf8_source(editor):
    from openalea.plantgl.gui.qt.QtGui import QTextCursor

    native = document_state("cpp", "<b>森林 🌳</b>\n")
    python = document_state("python", 'name = "森林🌳"\n')

    editor.restoreSimuState(native)
    assert editor.editorMode == "cpp"
    assert editor.getCode() == native.code
    editor.moveCursor(QTextCursor.End)
    editor.insertPlainText("// été")
    editor.saveSimuState(native)
    assert native.code == "<b>森林 🌳</b>\n// été"

    editor.restoreSimuState(python)
    assert editor.editorMode == "python"
    assert editor.getSourceText() == python.code
    assert editor.getCode() == 'name = "???"\n'
    editor.saveSimuState(python)

    editor.restoreSimuState(native)
    assert editor.editorMode == "cpp"
    assert editor.getCode() == native.code
    assert editor.textCursor().position() == native.cursor.position()


def test_cpp_highlighting_keeps_strings_and_comments_separate(editor):
    editor.setEditorMode("cpp")
    editor.setPlainText(
        '%language: cpp\n'
        '#include <cmath>\n'
        'const char* value = "🌳 // string"; constexpr int n = 1; // comment\n'
        '/* block comment\n'
        'string */ auto raw = R"tag(\n'
        '// string\n'
        ')tag"; true\n'
        'production:\n'
        'A --> B\n'
    )
    highlighter = editor.syntaxhighlighter
    highlighter.rehighlight()

    def foreground(line, word):
        block = editor.document().findBlockByNumber(line)
        start = block.text().index(word)
        position = len(block.text()[:start].encode("utf-16-le")) // 2
        return next(
            fmt.format.foreground().color()
            for fmt in block.layout().formats()
            if fmt.start <= position < fmt.start + fmt.length
        )

    assert foreground(0, "%language") == highlighter.lpykeywordFormat.foreground().color()
    assert foreground(1, "#include") == highlighter.keywordFormat.foreground().color()
    assert foreground(2, "// string") == highlighter.stringFormat.foreground().color()
    assert foreground(2, "constexpr") == highlighter.keywordFormat.foreground().color()
    assert foreground(2, "1") == highlighter.numberFormat.foreground().color()
    assert foreground(2, "// comment") == highlighter.commentFormat.foreground().color()
    assert foreground(4, "string") == highlighter.commentFormat.foreground().color()
    assert foreground(4, "auto") == highlighter.keywordFormat.foreground().color()
    assert foreground(5, "// string") == highlighter.stringFormat.foreground().color()
    assert foreground(6, "true") == highlighter.keywordFormat.foreground().color()
    assert foreground(8, "-->") == highlighter.lpykeywordFormat.foreground().color()


def test_cpp_comments_apply_only_to_the_selected_lines(editor):
    from openalea.plantgl.gui.qt.QtGui import QTextCursor

    source = "if (ready) {\n  produce F\n}"
    editor.setEditorMode("cpp")
    editor.setPlainText(source)
    cursor = editor.textCursor()
    cursor.setPosition(0)
    cursor.setPosition(editor.document().lastBlock().position(), QTextCursor.KeepAnchor)
    editor.setTextCursor(cursor)
    editor.comment()
    assert editor.getCode() == "//if (ready) {\n  //produce F\n}"
    editor.uncomment()
    assert editor.getCode() == source


def test_read_only_editor_ignores_comment_and_indent_actions(editor):
    from openalea.plantgl.gui.qt.QtCore import Qt
    from openalea.plantgl.gui.qt.QtTest import QTest

    source = "    // F(1)"
    editor.setEditorMode("cpp")
    editor.setPlainText(source)
    editor.selectAll()
    editor.setReadOnly(True)
    editor.comment()
    editor.uncomment()
    editor.tab()
    editor.untab()
    QTest.keyClick(editor, Qt.Key_Tab)
    QTest.keyClick(editor, Qt.Key_Return)
    assert editor.getSourceText() == source


def test_clearing_diagnostic_highlight_leaves_edits_and_undo_intact(editor):
    from openalea.plantgl.gui.qt.QtGui import QTextCursor

    native = document_state("cpp", "Axiom: F(missing)")
    editor.restoreSimuState(native)
    editor.hightlightError(1)
    assert editor.hasError
    assert not editor.document().isUndoAvailable()
    editor.moveCursor(QTextCursor.End)
    editor.insertPlainText(" // retained edit")
    editor.saveSimuState(native)
    editor.restoreSimuState(document_state("python", "Axiom: F"))
    editor.restoreSimuState(native)
    assert editor.getSourceText() == native.code
    assert not editor.hasError
    editor.undo()
    assert editor.getSourceText() == "Axiom: F(missing)"


@pytest.mark.parametrize(
    ("mode", "source", "indentation"),
    [
        ("cpp", "void Start() { // open", "  "),
        ("cpp", 'auto brace = "{";', ""),
        ("cpp", "// {", ""),
        ("cpp", "production:", ""),
        ("cpp", "production:\nShoot(length): // rule", "  "),
        ("cpp", "    produce F", "    "),
        ("python", "def start():", "  "),
    ],
)
def test_enter_uses_the_current_editing_mode(editor, mode, source, indentation):
    from openalea.plantgl.gui.qt.QtCore import Qt
    from openalea.plantgl.gui.qt.QtGui import QTextCursor
    from openalea.plantgl.gui.qt.QtTest import QTest

    editor.setEditorMode(mode)
    editor.setPlainText(source)
    editor.moveCursor(QTextCursor.End)
    QTest.keyClick(editor, Qt.Key_Return)
    assert editor.getCode() == source + "\n" + indentation
