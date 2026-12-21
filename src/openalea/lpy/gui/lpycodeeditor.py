import re

from openalea.plantgl.gui.qt import qt
from openalea.plantgl.gui.qt.QtCore import QMimeData, QObject, QPoint, QRegularExpression, QTimer, Qt, Signal
from openalea.plantgl.gui.qt.QtGui import QColor, QFont, QPainter, QPalette, QPen, QPixmap, QSyntaxHighlighter, QTextCharFormat, QTextCursor, QTextDocument, QTextFormat, QTextOption
from openalea.plantgl.gui.qt.QtWidgets import QLabel, QTextEdit, QWidget

_CPP_SECTIONS = r'production|decomposition|homomorphism|interpretation'
_CPP_DIRECTIVES = (
    r'Axiom|axiom|derivation length|maximum depth|group|endgroup|consider|ignore|'
    + _CPP_SECTIONS
    + r'|endlsystem|module|undeclare|lpyimport|'
      r'%language|%pastefile|%pastemodule'
)
_CPP_DIRECTIVE = re.compile(r'^([ \t]*)(?:' + _CPP_DIRECTIVES + r')(?!\w)')
_CPP_SECTION = re.compile(r'^(?:' + _CPP_SECTIONS + r')[ \t]*:$')
_CPP_PREPROCESSOR = re.compile(
    r'^[ \t]*#[ \t]*(?:include|include_next|import|define|undef|if|ifdef|ifndef|'
    r'elif|elifdef|elifndef|else|endif|line|error|warning|pragma|embed)\b'
)
_CPP_KEYWORDS = re.compile(
    r'\b(?:alignas|alignof|and|and_eq|asm|auto|bitand|bitor|bool|break|case|catch|char|'
    r'char8_t|char16_t|char32_t|class|compl|concept|const|consteval|constexpr|constinit|'
    r'const_cast|continue|co_await|co_return|co_yield|decltype|default|delete|do|double|'
    r'dynamic_cast|else|enum|explicit|export|extern|false|float|for|friend|goto|if|inline|'
    r'int|long|mutable|namespace|new|noexcept|not|not_eq|nullptr|operator|or|or_eq|private|'
    r'protected|public|register|reinterpret_cast|requires|return|short|signed|sizeof|static|'
    r'static_assert|static_cast|struct|switch|template|this|thread_local|throw|true|try|'
    r'typedef|typeid|typename|union|unsigned|using|virtual|void|volatile|wchar_t|while|xor|xor_eq)\b'
)
_CPP_TOKENS = re.compile(
    r'(?P<line_comment>//.*)|(?P<block_comment>/\*)|'
    r'(?P<raw_string>(?<!\w)(?:u8|[uUL])?R"(?P<delimiter>[^\s()\\]{0,16})\()|'
    r"""(?P<string>(?:(?<!\w)(?:u8|[uUL]))?(?:"(?:\\.|[^"\\])*"?|'(?:\\.|[^'\\])*'?))|"""
    r"(?P<number>(?<!\w)(?:0[xX][0-9a-fA-F']+|0[bB][01']+|"
    r"(?:[0-9][0-9']*(?:\.[0-9']*)?|\.[0-9][0-9']*)(?:[eE][+-]?[0-9][0-9']*)?)"
    r"[uUlLfFzZ]*(?!\w))"
)
_CPP_PRODUCTION_ARROW = re.compile(r'-static->|-->')
_CPP_PRODUCTION = re.compile(r'\b(?:produce|nproduce|makestring)\b')


def _cppLine(text, continuation=None):
    """Return layout with comments and strings masked, their spans, and the next line's delimiter."""
    layout = list(text)
    tokens = []
    start = pos = 0

    def mask(start, end, kind):
        layout[start:end] = ' ' * (end - start)
        tokens.append((start, end, kind))

    while continuation is not None or pos < len(text):
        if continuation is not None:
            close = text.find(continuation, pos)
            end = len(text) if close < 0 else close + len(continuation)
            mask(start, end, 'comment' if continuation == '*/' else 'string')
            if close < 0:
                break
            pos = end
            continuation = None
        match = _CPP_TOKENS.search(text, pos)
        if match is None:
            break
        start, pos = match.span()
        if match.lastgroup == 'block_comment':
            continuation = '*/'
        elif match.lastgroup == 'raw_string':
            continuation = ')' + match['delimiter'] + '"'
        elif match.lastgroup == 'line_comment':
            mask(start, pos, 'comment')
        elif match.lastgroup == 'string':
            mask(start, pos, 'string')
        else:
            tokens.append((start, pos, 'number'))
    return ''.join(layout), tokens, continuation

class LineData:
    def __init__(self,i = None,p = None):
        self.imbricatedParanthesis = i
        self.previousProductionState = p

class IdGenerator:
    def __init__(self):
        self.id = 0
        self.stack = []
    def __call__(self):
        if len(self.stack) > 1 :
            return self.stack.pop(0)
        else :
            i = self.id
            self.id += 1
            return i
    def release(self,i):
        self.stack.append(i)
        
class LpySyntaxHighlighter(QSyntaxHighlighter):
    # Keep C++ states above the legacy production states, without setting their 0x2 flag.
    cppStateBase = 1 << 28

    def __init__(self,editor):
        QSyntaxHighlighter.__init__(self,editor)
        self.rules = []
        self.lpykeywordFormat = QTextCharFormat()
        self.lpykeywordFormat.setForeground(Qt.darkMagenta)
        self.lpykeywordFormat.setFontWeight(QFont.Bold)
        self.lpykeywords = ['Axiom:','production','homomorphism','interpretation',
                            'decomposition','endlsystem','group','endgroup',
                            'derivation length','maximum depth','produce','nproduce','nsproduce','makestring','-->',
                            'consider:','ignore:','forward','backward','isForward','extern',
                            'Start','End','StartEach','EndEach','getGroup','useGroup','getIterationNb',
                            'module','-static->','@static','lpyimport','%pastefile','%pastemodule']
        for pattern in self.lpykeywords:
            self.rules.append((QRegularExpression(pattern),self.lpykeywordFormat))
        self.keywordFormat = QTextCharFormat()
        self.keywordFormat.setForeground(Qt.blue)
        self.keywordFormat.setFontWeight(QFont.Bold)
        import keyword
        self.pykeywords = keyword.kwlist + keyword.softkwlist + ['None','range','xrange', 'True','False','int','float','str','tuple','list']
        for pattern in self.pykeywords:
            self.rules.append((QRegularExpression(pattern),self.keywordFormat))
        self.delimiterFormat = QTextCharFormat()
        self.delimiterFormat.setForeground(Qt.darkBlue)
        self.delimiterFormat.setFontWeight(QFont.Bold)
        self.delimiterkeywords = '[](){}+-*/:<>='
        self.exprules = []
        self.prodFormat = QTextCharFormat()
        self.prodFormat.setForeground(Qt.black)
        self.prodFormat.setFontWeight(QFont.Bold)
        self.prodkeywords = ['Axiom:','module','produce','nproduce','nsproduce','makestring','-->','-static->','ignore:','consider:']
        for pattern in self.prodkeywords:
            self.exprules.append((QRegularExpression(pattern+'.*$'),len(pattern),self.prodFormat,0))
        self.funcFormat = QTextCharFormat()
        self.funcFormat.setForeground(Qt.magenta)
        self.exprules.append((QRegularExpression('def[ \t]+.*\\('),3,self.funcFormat,1))
        self.stringFormat = QTextCharFormat()
        self.stringFormat.setForeground(Qt.darkGray)
        self.exprules.append((QRegularExpression('\"[^\"]*\"'),0,self.stringFormat,0))
        self.exprules.append((QRegularExpression("\'[^\']*\'"),0,self.stringFormat,0))
        self.tabFormat = QTextCharFormat()
        self.tabFormat.setBackground(QColor(220,220,220))
        self.spaceFormat = QTextCharFormat()
        self.spaceFormat.setBackground(QColor(240,240,240))
        self.tabRule = QRegularExpression("^[ \t]+")
        self.numberFormat = QTextCharFormat()
        self.numberFormat.setForeground(Qt.red)
        self.exprules.append((QRegularExpression('\\d+(\\.\\d+)?(e[\\+\\-]?\\d+)?'),0,self.numberFormat,0))        
        self.commentFormat = QTextCharFormat()
        self.commentFormat.setForeground(Qt.darkGreen)
        self.lsysruleExp = [QRegularExpression('.+:'),QRegularExpression('.+\\-\\->'), QRegularExpression('.+\\-static\\->')]
        self.commentExp = QRegularExpression('#.+$')
        self.ruleCommentExp = QRegularExpression('[ \t]+#.+$')
        self.prodbegExp =  QRegularExpression('[n]produce[ \t]*.')
        self.setCurrentBlockState(0)
        self.activated = True
        self.tabviewactivated = True
        self.lineid = IdGenerator()
        self.linedata = {}
        self.editorMode = 'python'
        self.cppContinuations = {None: 0}
        self.cppDelimiters = [None]
    def setDocument(self,doc):
        QSyntaxHighlighter.setDocument(self,doc)
    def genlineid(self):
        return (self.lineid() << 2) +2
    def releaselinedata(self,lid):
        del self.linedata[lid]
        i =  ((lid-2) >> 2) 
        self.lineid.release(i)    
    def setActivation(self,value):
        self.activated = value
        self.rehighlight()
    def setTabViewActivation(self,value):
        self.tabviewactivated = value
        self.rehighlight()
    def cppContinuation(self, state):
        if state >= self.cppStateBase:
            return self.cppDelimiters[(state - self.cppStateBase) >> 2]
        return None

    def cppRuleHeader(self, layout, state):
        return (
            state >= self.cppStateBase and state & 1 and layout
            and not layout[0].isspace() and not _CPP_DIRECTIVE.match(layout)
            and layout.endswith(':')
        )

    def highlightCppBlock(self, text):
        current = self.currentBlockState()
        if current in self.linedata:
            self.releaselinedata(current)
        previous = self.previousBlockState()
        layout, tokens, continuation = _cppLine(text, self.cppContinuation(previous))
        code = layout.rstrip()
        inRules = previous >= self.cppStateBase and previous & 1
        if _CPP_SECTION.fullmatch(code):
            inRules = True
        elif code == 'endlsystem':
            inRules = False
        if continuation not in self.cppContinuations:
            self.cppContinuations[continuation] = len(self.cppDelimiters)
            self.cppDelimiters.append(continuation)
        state = self.cppStateBase + (self.cppContinuations[continuation] << 2) + inRules
        self.setCurrentBlockState(state)
        if not self.activated:
            return

        # Qt format offsets count UTF-16 code units.
        offsets = [0]
        for char in text:
            offsets.append(offsets[-1] + (2 if ord(char) > 0xffff else 1))

        def setFormat(start, end, fmt):
            self.setFormat(offsets[start], offsets[end] - offsets[start], fmt)

        for index, char in enumerate(layout):
            if char in self.delimiterkeywords:
                setFormat(index, index + 1, self.delimiterFormat)
        if self.cppRuleHeader(code, state) or (inRules and _CPP_PRODUCTION_ARROW.search(code)):
            setFormat(0, len(code), self.prodFormat)
        for match in _CPP_KEYWORDS.finditer(layout):
            setFormat(*match.span(), self.keywordFormat)
        match = _CPP_PREPROCESSOR.match(layout)
        if match:
            start = len(layout) - len(layout.lstrip(' \t'))
            setFormat(start, match.end(), self.keywordFormat)
        match = _CPP_DIRECTIVE.match(layout)
        if match:
            setFormat(match.end(1), match.end(), self.lpykeywordFormat)
        for pattern in (_CPP_PRODUCTION_ARROW, _CPP_PRODUCTION):
            for match in pattern.finditer(layout):
                setFormat(*match.span(), self.lpykeywordFormat)
        formats = {'string': self.stringFormat, 'comment': self.commentFormat, 'number': self.numberFormat}
        for start, end, kind in tokens:
            setFormat(start, end, formats[kind])
        if self.tabviewactivated:
            for index, char in enumerate(text):
                if char not in ' \t':
                    break
                setFormat(index, index + 1, self.tabFormat if char == '\t' else self.spaceFormat)

    def highlightBlock(self,text):
      text = str(text)
      if self.editorMode == 'cpp':
        self.highlightCppBlock(text)
        return
      if self.activated:
        # Keep Python indexing aligned with the offsets returned by QRegularExpression.
        indexed = ''.join(c if ord(c) <= 0xffff else c * 2 for c in text)
        lentxt = len(indexed)
        prevst = self.currentBlockState() 
        if text.find('production:') >= 0:
            self.setCurrentBlockState(1)
        elif text.find('endlsystem') >= 0:
            self.setCurrentBlockState(0)
        elif self.previousBlockState() == -1:
            self.setCurrentBlockState(0)
        elif self.previousBlockState() & 2:
            st = self.linedata.get(self.previousBlockState(),None)
            if not st is None:
               imbricatedParanthesis = st.imbricatedParanthesis
            for i,c in enumerate(indexed):
                if c == '(': imbricatedParanthesis += 1
                if c == ')': 
                    imbricatedParanthesis -= 1
                    if imbricatedParanthesis <= 0:
                        break
            if imbricatedParanthesis <= 0:
                self.setFormat(0,i,self.prodFormat)
                lid = self.currentBlockState()
                self.setCurrentBlockState(st.previousProductionState)
            else:
                self.setFormat(0,lentxt,self.prodFormat)
                lid = self.currentBlockState()
                if lid < 0 or (lid & 2) == 0 :
                    lid = self.genlineid()
                else :
                    if self.linedata[lid].imbricatedParanthesis != imbricatedParanthesis :
                       self.releaselinedata(lid)
                       lid = self.genlineid()
                self.linedata[lid] = LineData(imbricatedParanthesis,st.previousProductionState)
                self.setCurrentBlockState(lid)
        else:
            self.setCurrentBlockState(self.previousBlockState())
        if prevst > 0 and (prevst & 2) and self.currentBlockState() < 2:
            self.releaselinedata(prevst)
        for i,c in enumerate(indexed):
            if c in self.delimiterkeywords:
                self.setFormat(i, 1, self.delimiterFormat)
        if self.currentBlockState() == 1:
            if lentxt > 0 and not text[0] in " \t":
                for ruleExp in self.lsysruleExp:
                    match = ruleExp.match(text)
                    index = match.capturedStart()
                    if index >= 0:
                        length = match.capturedLength()
                        self.setFormat(index, length, self.prodFormat)
                        break
        for rule in self.rules:
            expression = rule[0]
            matches = expression.globalMatch(text)
            while(matches.hasNext()):
                match = matches.next()
                index = match.capturedStart()
                index_end = match.capturedEnd()
                length = match.capturedLength()
                if ((index==0 or not indexed[index-1].isalnum()) and
                   (index_end == lentxt or not indexed[index_end].isalnum())):
                    self.setFormat(index, length, rule[1])

            #index = expression.indexIn(text)
            #while index >= 0:
            #    length = expression.matchedLength()
            #    if ((index == 0 or not text[index-1].isalnum()) and 
            #       (index+length == lentxt or not text[index+length].isalnum())):
            #        self.setFormat(index, length, rule[1])
            #    index = expression.indexIn(text, index + length)
        for rule in self.exprules:
            expression = rule[0]
            #index = expression.indexIn(text)
            matches = expression.globalMatch(text)
            #while index >= 0:
            while(matches.hasNext()):
                match = matches.next()
                index = match.capturedStart()
                index_end = match.capturedEnd()
                length = index_end - index
                #length = expression.matchedLength()
                if index == 0 or not indexed[index-1].isalnum():
                    self.setFormat(index+rule[1], length-rule[1]-rule[3], rule[2])
                    #mt = expression.cap(0)
                    mt = match.capturedTexts()[0]
                    ei_m = self.prodbegExp.match(mt)
                    #ei = self.prodbegExp.indexIn(mt)
                    ei = ei_m.capturedStart()
                    if ei >= 0 and str(ei_m.captured(0))[-1] == '(':
                    #if ei >= 0 and str(self.prodbegExp.cap(0))[-1] == '(':
                        previousProductionState = self.previousBlockState()
                        imbricatedParanthesis = 1
                        for c in mt[ei_m.capturedEnd() +1:]:
                        #for c in mt[ei+len(self.prodbegExp.cap(0))+1:]:
                          if c == '(': imbricatedParanthesis += 1
                          if c == ')': 
                            imbricatedParanthesis -= 1
                            if imbricatedParanthesis <= 0:
                               self.setCurrentBlockState(previousProductionState)
                               break
                        if imbricatedParanthesis > 0:
                            lid = self.genlineid()
                            self.setCurrentBlockState(lid)
                            self.linedata[lid] = LineData(imbricatedParanthesis,previousProductionState)                        
                #index = expression.indexIn(text, index + length)
        if self.tabviewactivated:
            match = self.tabRule.match(text)
            #index = self.tabRule.indexIn(text)
            index = match.capturedStart()
            if index >= 0:
                end_m = match.capturedEnd()
                #length = self.tabRule.matchedLength()
                #for i in range(index,index+length):
                for i in range(index, end_m):
                    if text[i] == '\t':
                        self.setFormat(i, 1 , self.tabFormat)
                    else:
                        self.setFormat(i, 1 , self.spaceFormat)
        commentExp = self.commentExp #if self.currentBlockState() == 0 else self.ruleCommentExp
        matches = commentExp.globalMatch(text)
        #index = commentExp.indexIn(text)
        #while index >= 0:
        while matches.hasNext():
            m = matches.next()
            index = m.capturedStart()
            length = m.capturedEnd()
            #length = commentExp.matchedLength()
            self.setFormat(index, length, self.commentFormat)
            #index = commentExp.indexIn(text,index+length+2)
    
class Margin(QWidget):
    
    lineClicked = Signal(int)

    def __init__(self,parent,editor):
        QWidget.__init__(self,parent)
        self.editor = editor
        self.showLines = True
        self.markers = {}
        self.markerStack = {}
        self.markerType = {}

    def paintEvent( self, paintEvent ):
        if self.showLines:
            maxheight = self.editor.viewport().height()
            maxline = self.editor.document().blockCount()
            painter = QPainter(self)
            painter.setPen(QPen(QColor(100,100,100)))
            h = 0
            line = -1
            while h < maxheight and line < maxline:
                cursor = self.editor.cursorForPosition(QPoint(1,h))
                nline = cursor.blockNumber()+1
                rect = self.editor.cursorRect(cursor)
                if nline > line:
                    line = nline
                    painter.drawText(0,rect.top()+2,40,rect.height()+2, Qt.AlignHCenter|Qt.AlignTop,str(line))
                    m = self.markers.get(line,None)
                    if not m is None:
                        lm = self.markerStack.get(line,None)
                        if not lm is None:
                            for slm in lm:
                                painter.drawPixmap(32,rect.top()+2,self.markerType[slm])
                        painter.drawPixmap(32,rect.top()+2,self.markerType[m])
                h = rect.top()+rect.height()+1
            painter.end()
    
    def mousePressEvent( self, event ):
        line = self.editor.cursorForPosition(event.pos()).blockNumber() 
        self.lineClicked.emit(line+1)
        #self.emit(SIGNAL("lineClicked(int)"),)
    def clear( self ):
        self.removeAllMarkers()
        self.markerType = {}
    def hasMarker(self):
        return len(self.markers) != 0
    def setMarkerAt(self,line,id):
        self.markers[line] = id
        if line in self.markerStack:
            del self.markerStack[line]
        self.update()
    def hasMarkerAt(self,line):
        return line in self.markers
    def hasMarkerTypeAt(self,line,id):
        if line in self.markers :
            if self.markers[line] == id: return True
            if line in self.markerStack:
                if id in self.markerStack[line]:
                    return True
        return False
    def getCurrentMarkerAt(self,line):
        return self.markers[line]
    def removeCurrentMarkerAt(self,line):
        del self.markers[line]
        if line in self.markerStack:
            self.markers[line] = self.markerStack[line].pop()
            if len(self.markerStack[line]) == 0:
                del self.markerStack[line]
        self.update()
    def removeMarkerTypeAt(self,line,id):
        if self.markers[line] == id:
            self.removeCurrentMarkerAt(line)
        else:
            self.markerStack[line].remove(id)
            if len(self.markerStack[line]) == 0:
                del self.markerStack[line]
        self.update()
    def removeAllMarkersAt(self,line):
        if line in self.marker:
            del self.markers[line]
        if line in self.markerStack:
            del self.markerStack[line]        
        self.update()
    def removeAllMarkers(self):
        self.markers = {}
        self.markerStack = {}        
        self.update()
    def addMarkerAt(self,line,id):
        val = self.markers.get(line,None)
        if not val is None:
            if line not in self.markerStack:
                self.markerStack[line] = []
            self.markerStack[line].append(val)
        self.markers[line] = id
        self.update()    
    def appendMarkerAt(self,line,id):
        val = self.markers.get(line,None)
        if not val is None:
            if line not in self.markerStack:
                self.markerStack[line] = []
            self.markerStack[line].append(id)
        else:
            self.markers[line] = id
        self.update()    
    def defineMarker(self,id,pixmap):
        self.markerType[id] = pixmap
    def getAllMarkers(self,id):
        return set([l for l,lid in self.markers.items() if id == lid]).union(set([l for l,lids in self.markerStack.items() if id in lids]))
    def decalMarkers(self,line,decal = 1):
        markers = {}
        markerStack = {}
        if decal < 0:
          for l,v in self.markers.items():
            if l <= line+decal:
                markers[l] = v
            elif l > line:
                markers[l+decal] = v
          for l,v in self.markerStack.items():
            if l <= line+decal:
                markerStack[l] = v
            elif l > line:
                markerStack[l+decal] = v        
        if decal > 0:
          for l,v in self.markers.items():
            if l < line:
                markers[l] = v
            else:
                markers[l+decal] = v
          for l,v in self.markerStack.items():
            if l < line:
                markerStack[l] = v
            else:
                markerStack[l+decal] = v
        if decal != 0:
            self.markers = markers
            self.markerStack = markerStack
            self.update()
    def saveState(self,obj):
        obj.markersState = (self.markers,self.markerStack)
    def restoreState(self,obj):
        if hasattr(obj,'markersState'):
            self.markers,self.markerStack = obj.markersState
        else:
            self.removeAllMarkers()
        
ErrorMarker,BreakPointMarker,CodePointMarker = list(range(3))

class LpyCodeEditor(QTextEdit):
    def __init__(self,parent):
        QTextEdit.__init__(self,parent)
        self.editor = None
        self.setAcceptDrops(True)
        self.setWordWrapMode(QTextOption.WrapAnywhere)
        self.findEdit = None
        self.gotoEdit = None
        self.matchCaseButton = None
        self.wholeWordButton = None
        self.nextButton = None
        self.previousButton = None
        self.replaceEdit = None
        self.replaceButton = None
        self.replaceAllButton = None
        self.replaceTab = True
        self.indentation = '  '
        self.hasError = False
        self.defaultdoc = self.document().clone()
        self.setDocument(self.defaultdoc)
        self.syntaxhighlighter = LpySyntaxHighlighter(self)
        self.zoomFactor = 0
        self.editionFont = None
        #self.syntaxhighlighter.setDocument(self.defaultdoc)
    def initWithEditor(self,lpyeditor):
        self.editor = lpyeditor
        self.findEdit = lpyeditor.findEdit
        self.frameFind = lpyeditor.frameFind
        self.gotoEdit = lpyeditor.gotoEdit
        self.matchCaseButton = lpyeditor.matchCaseButton
        self.wholeWordButton = lpyeditor.wholeWordButton
        self.nextButton = lpyeditor.findNextButton
        self.previousButton = lpyeditor.findPreviousButton
        self.replaceEdit = lpyeditor.replaceEdit
        self.replaceButton = lpyeditor.replaceButton
        self.replaceAllButton = lpyeditor.replaceAllButton
        self.statusBar = lpyeditor.statusBar()
        self.positionLabel = QLabel(self.statusBar)
        self.statusBar.addPermanentWidget(self.positionLabel)
        self.findEdit.textEdited.connect(self.findText)

        lpyeditor.actionFind.triggered.connect(self.focusFind)
        self.findEdit.returnPressed.connect(self.setFocus)
        self.gotoEdit.returnPressed.connect(self.gotoLineFromEdit)
        self.gotoEdit.returnPressed.connect(self.setFocus)
        self.previousButton.pressed.connect(self.findPreviousText)
        self.nextButton.pressed.connect(self.findNextText)
        self.replaceButton.pressed.connect(self.replaceText)
        self.replaceAllButton.pressed.connect(self.replaceAllText)
        self.cursorPositionChanged.connect(self.printCursorPosition)
        lpyeditor.actionZoomIn.triggered.connect(self.zoomInEvent)
        lpyeditor.actionZoomOut.triggered.connect(self.zoomOutEvent)
        lpyeditor.actionNoZoom.triggered.connect(self.resetZoom)
        lpyeditor.actionGoto.triggered.connect(self.setLineInEdit)

        self.defaultEditionFont = self.currentFont()
        self.defaultPointSize = self.currentFont().pointSize()
        self.setViewportMargins(50,0,0,0)
        self.sidebar = Margin(self,self)
        self.sidebar.setGeometry(0,0,50,100)
        self.sidebar.defineMarker(ErrorMarker,QPixmap(':/images/icons/warningsErrors16.png'))
        self.sidebar.defineMarker(BreakPointMarker,QPixmap(':/images/icons/BreakPoint.png'))
        self.sidebar.defineMarker(CodePointMarker,QPixmap(':/images/icons/greenarrow16.png'))
        self.sidebar.show() 
        self.sidebar.lineClicked.connect(self.checkLine)
    def checkLine(self,line):
        self.statusBar.showMessage("Line "+str(line)+" clicked",2000)
        if self.sidebar.hasMarkerAt(line):
            if self.hasError and self.errorLine == line:
                self.clearErrorHightlight()
            elif self.sidebar.hasMarkerTypeAt(line,BreakPointMarker):
                self.sidebar.removeMarkerTypeAt(line,BreakPointMarker)
            else:
                self.sidebar.appendMarkerAt(line,BreakPointMarker)
        else:
            self.sidebar.setMarkerAt(line,BreakPointMarker)
    def resizeEvent(self,event):
        self.sidebar.setGeometry(0,0,48,self.height())
        QTextEdit.resizeEvent(self,event)
    def scrollContentsBy(self,dx,dy):
        self.sidebar.update()
        self.sidebar.setFont(QFont(self.currentFont()))
        QTextEdit.scrollContentsBy(self,dx,dy)
    def focusInEvent ( self, event ):
        if self.editor : self.editor.currentSimulation().monitorfile()
        return QTextEdit.focusInEvent ( self, event )
    def setReplaceTab(self,value):
        self.replaceTab = value
    def tabSize(self):
        return len(self.indentation)
    def setTabSize(self, value):
        assert value > 0
        self.indentation = ' '*value
        self.setTabStopWidth(value*self.currentFont().pointSize())
    @property
    def editorMode(self):
        return self.syntaxhighlighter.editorMode

    def setEditorMode(self, mode):
        if mode != self.editorMode:
            self.syntaxhighlighter.editorMode = mode
            self.syntaxhighlighter.rehighlight()

    def setLpyDocument(self,document,editor_mode=None):
        if editor_mode is not None:
            self.syntaxhighlighter.editorMode = editor_mode
        self.syntaxhighlighter.setDocument(document)
        LpyCodeEditor.setDocument(self,document)
        self.syntaxhighlighter.rehighlight()
        self.applyZoom()
        if not self.editionFont is None and self.editionFont!= document.defaultFont() :
            document.setDefaultFont(self.editionFont)
    def zoomInEvent(self):
        self.zoomFactor += 1
        self.zoomIn()
    def zoomOutEvent(self):
        self.zoomFactor -= 1
        self.zoomOut()
    def resetZoom(self):
        if self.zoomFactor > 0:
            self.zoomOut(self.zoomFactor)
        elif self.zoomFactor < 0:
            self.zoomIn(-self.zoomFactor)
        self.zoomFactor = 0
    def applyZoom(self):
        self.zoomIn()
        self.zoomOut()
    def printCursorPosition(self):
        cursor = self.textCursor()
        self.positionLabel.setText('Line '+str(cursor.blockNumber()+1)+', Column '+str(cursor.columnNumber())+' ('+str(cursor.position())+')')
    def keyPressEvent(self,event):
        if self.isReadOnly():
            return super().keyPressEvent(event)
        if self.hasError:
            self.clearErrorHightlight()
        lcursor = self.textCursor()
        bbn = lcursor.blockNumber()
        if lcursor.selectionStart() == lcursor.selectionEnd() and (event.key() == Qt.Key_Delete or event.key() == Qt.Key_Backspace):
            if event.key() == Qt.Key_Backspace:
                lcursor.movePosition(QTextCursor.PreviousCharacter,QTextCursor.KeepAnchor)
            else:
                lcursor.movePosition(QTextCursor.NextCharacter,QTextCursor.KeepAnchor)
        if event.key() == Qt.Key_Tab and lcursor.hasSelection():
            if event.modifiers() == Qt.NoModifier:
                self.tab()
            else:
                self.untab()
        else:
            seltxt = lcursor.selection().toPlainText()
            sbn = seltxt.count('\n')
            rev = self.document().revision()
            QTextEdit.keyPressEvent(self,event)
            if event.key() == Qt.Key_Return or event.key() == Qt.Key_Enter:
                self.returnEvent()
                sbn -=1
            elif event.key() == Qt.Key_Tab :
                self.tabEvent()
            if rev != self.document().revision():
                self.sidebar.decalMarkers(bbn+sbn,-sbn)        
    def returnEvent(self):
        if self.editorMode == 'cpp':
            self.cppReturnEvent()
            return
        cursor = self.textCursor()
        beg = cursor.selectionStart()
        end = cursor.selectionEnd()
        if beg == end:
            pos = cursor.position()
            ok = cursor.movePosition(QTextCursor.PreviousBlock,QTextCursor.MoveAnchor)
            if not ok: return
            txtok = True
            txt = ''
            while txtok:
                ok = cursor.movePosition(QTextCursor.NextCharacter,QTextCursor.KeepAnchor)
                if not ok: break
                txt2 = str(cursor.selection().toPlainText())
                txtok = (txt2[-1] in ' \t')
                if txtok:
                    txt = txt2
            cursor.setPosition(pos)
            ok = cursor.movePosition(QTextCursor.PreviousBlock,QTextCursor.MoveAnchor)
            if ok:
                ok = cursor.movePosition(QTextCursor.EndOfBlock,QTextCursor.MoveAnchor)
                if ok:
                    txtok = True
                    while txtok:
                        ok = cursor.movePosition(QTextCursor.PreviousCharacter,QTextCursor.KeepAnchor)
                        if not ok: break
                        txt2 = str(cursor.selection().toPlainText())
                        txtok = (txt2[0] in ' \t')
                        if not txtok:
                            if txt2[0] == ':':
                                txt += self.indentation
            cursor.setPosition(pos)
            cursor.joinPreviousEditBlock()
            cursor.insertText(txt)
            cursor.endEditBlock()
    def cppReturnEvent(self):
        cursor = self.textCursor()
        previous = cursor.block().previous()
        if cursor.hasSelection() or not previous.isValid():
            return

        text = previous.text()
        indent = text[:len(text) - len(text.lstrip(' \t'))]
        highlighter = self.syntaxhighlighter
        layout, _, _ = _cppLine(text, highlighter.cppContinuation(previous.previous().userState()))
        code = layout.rstrip()
        if code.endswith('{') or highlighter.cppRuleHeader(code, previous.userState()):
            indent += self.indentation if self.replaceTab else '\t'
        cursor.joinPreviousEditBlock()
        cursor.insertText(indent)
        cursor.endEditBlock()

    def tabEvent(self):
        if self.replaceTab:
            cursor = self.textCursor()
            if cursor.hasSelection():
                cursor.joinPreviousEditBlock()
                cursor.deletePreviousChar() 
                self.tab(cursor)
                cursor.endEditBlock()        
            else:
                cursor.joinPreviousEditBlock()
                cursor.deletePreviousChar() 
                cursor.insertText(self.indentation)
                cursor.endEditBlock()        
    def getFindOptions(self):
        options = QTextDocument.FindFlags()
        if self.matchCaseButton.isChecked():
            options |= QTextDocument.FindCaseSensitively
        if self.wholeWordButton.isChecked():
            options |= QTextDocument.FindWholeWords
        return options
    def cursorAtStart(self):
        cursor = self.textCursor()
        cursor.setPosition(0,QTextCursor.MoveAnchor)
        self.setTextCursor(cursor)            
    def focusFind(self):
        if not self.frameFind.isVisible():
            self.setfindEditColor(QColor(255,255,255))
            self.frameFind.show()
            cursor = self.textCursor()
            if cursor.hasSelection() :
                self.findEdit.setText(cursor.selectedText())
            self.findEdit.selectAll()
            self.findEdit.setFocus()
        else:
            cursor = self.textCursor()
            if not cursor.hasSelection() or cursor.selectedText() == self.findEdit.text():
                self.findNextText()
            elif cursor.hasSelection():
                self.findEdit.setText(cursor.selectedText())
                self.findEdit.selectAll()
                self.findEdit.setFocus()
            
    def findNextText(self):        
        txt = self.findEdit.text()
        found = self.find(txt,self.getFindOptions())
        if found:
            self.setFocus()
            self.setfindEditColor(QColor(255,255,255))
        else:
            #self.statusBar.showMessage('Text not found !',2000)
            self.findEndOFFile()
            self.cursorAtStart()
            self.setfindEditColor(QColor(255,100,100))
    def setfindEditColor(self,color):
        palette = self.findEdit.palette()
        palette.setColor(QPalette.Base,color)
        self.findEdit.setPalette(palette)
    def findEndOFFile(self):
            q = QLabel('Text not found !')
            q.setPixmap(QPixmap(':/images/icons/wrap.png'))
            self.statusBar.addWidget(q)
            self.statusBar.showMessage('     End of page found, restart from top !',2000)
            QTimer.singleShot(2000,lambda : self.statusBar.removeWidget(q))            
    def findPreviousText(self):
        txt = self.findEdit.text()
        found = self.find(txt,QTextDocument.FindBackward|self.getFindOptions())
        if found:
            self.setFocus()
        else:
            
            self.findEndOFFile()
            self.cursorAtStart()
    def findText(self,txt):
        cursor = self.textCursor()
        cursor.setPosition(0,QTextCursor.MoveAnchor)
        self.setTextCursor(cursor)
        self.find(txt,self.getFindOptions())
    def replaceText(self):
        txt = self.findEdit.text()
        cursor = self.textCursor()
        if cursor.selectedText() == txt:
            cursor.beginEditBlock()
            cursor.removeSelectedText() 
            cursor.insertText(self.replaceEdit.text())
            cursor.endEditBlock()
            self.find(txt,self.getFindOptions())
        else:
            self.findNextText()
    def replaceAllText(self):
        txt = self.findEdit.text()
        cursor = self.textCursor()
        if cursor.selectedText() == txt:        
            nboccurrence = 1
            cursor.beginEditBlock()
            cursor.removeSelectedText()
            cursor.insertText(self.replaceEdit.text())
            found = self.find(txt,self.getFindOptions())
            while found :
                nboccurrence += 1
                cursor = self.textCursor()
                cursor.removeSelectedText()
                cursor.insertText(self.replaceEdit.text())
                found = self.find(txt,self.getFindOptions())            
            cursor.endEditBlock()
            self.statusBar.showMessage('Replace '+str(nboccurrence)+' occurrences.',5000)
            self.cursorAtStart()
        else:
            self.findNextText()
    def setSyntaxHighLightActivation(self,value):
        self.syntaxhighlighter.setActivation(value)
    def isSyntaxHighLightActivated(self):
        return self.syntaxhighlighter.activated
    def setTabHighLightActivation(self,value):
        self.syntaxhighlighter.setTabViewActivation(value)
    def isTabHighLightActivated(self):
        return self.syntaxhighlighter.tabviewactivated
    def canInsertFromMimeData(self,source):
        if source.hasUrls():
            return True
        else: return source.hasText()
            # return qt.QtGui.QTextEdit.canInsertFromMimeData(self,source)
    def insertFromMimeData(self,source):
        if source.hasUrls():
            if not self.editor is None:
                url = source.urls()[0]
                if len(url.host()) == 0 and url.path().startswith("/.file/id="):
                    import os
                    cmd = """osascript -e 'get posix path of posix file "{}" -- kthxbai'""".format(url.path())
                    path = os.popen(cmd).read().strip()
                else:
                    path = url.toLocalFile()
                self.editor.openfile(path)
        else : 
            nsource = QMimeData()
            nsource.setText(source.text())
            return QTextEdit.insertFromMimeData(self,nsource)
    def comment(self):
        if self.isReadOnly():
            return
        if self.editorMode == 'cpp':
            self.commentCppLines()
            return
        cursor = self.textCursor()
        beg = cursor.selectionStart()
        end = cursor.selectionEnd()
        pos = cursor.position()
        cursor.beginEditBlock() 
        cursor.setPosition(beg,QTextCursor.MoveAnchor)
        cursor.movePosition(QTextCursor.StartOfBlock,QTextCursor.MoveAnchor)
        while cursor.position() <= end:
            cursor.insertText('#')
            oldpos = cursor.position()
            cursor.movePosition(QTextCursor.NextBlock,QTextCursor.MoveAnchor)
            if cursor.position() == oldpos:
                break
            end+=1
        cursor.endEditBlock()
        cursor.setPosition(pos,QTextCursor.MoveAnchor)
    def uncomment(self):
        if self.isReadOnly():
            return
        if self.editorMode == 'cpp':
            self.commentCppLines(uncomment=True)
            return
        cursor = self.textCursor()
        beg = cursor.selectionStart()
        end = cursor.selectionEnd()
        pos = cursor.position()
        cursor.beginEditBlock()
        cursor.setPosition(beg,QTextCursor.MoveAnchor)
        cursor.movePosition(QTextCursor.StartOfBlock,QTextCursor.MoveAnchor)
        while cursor.position() <= end:
            m = cursor.movePosition(QTextCursor.NextCharacter,QTextCursor.KeepAnchor)
            if True:
                if cursor.selectedText() == '#':
                        cursor.deleteChar()
                end-=1
            cursor.movePosition(QTextCursor.Down,QTextCursor.MoveAnchor)
            cursor.movePosition(QTextCursor.Left,QTextCursor.MoveAnchor)
        cursor.endEditBlock()
        cursor.setPosition(pos,QTextCursor.MoveAnchor)
    def commentCppLines(self, uncomment=False):
        cursor = self.textCursor()
        block = self.document().findBlock(cursor.selectionStart())
        last = self.document().findBlock(cursor.selectionEnd())
        if cursor.hasSelection() and cursor.selectionEnd() == last.position():
            last = last.previous()

        cursor.beginEditBlock()
        while block.isValid() and block.blockNumber() <= last.blockNumber():
            text = block.text()
            code = text.lstrip(' \t')
            start = block.position() + len(text) - len(code)
            cursor.setPosition(start)
            if not uncomment:
                cursor.insertText('//')
            elif code.startswith('//'):
                cursor.setPosition(start + 2, QTextCursor.KeepAnchor)
                cursor.removeSelectedText()
            block = block.next()
        cursor.endEditBlock()

    def tab(self, initcursor = None):
        if self.isReadOnly():
            return
        if initcursor == False:
            initcursor = None
        cursor = self.textCursor() if initcursor is None else initcursor
        beg = cursor.selectionStart()
        end = cursor.selectionEnd()
        pos = cursor.position()
        if not initcursor : cursor.beginEditBlock()
        cursor.setPosition(beg,QTextCursor.MoveAnchor)
        cursor.movePosition(QTextCursor.StartOfBlock,QTextCursor.MoveAnchor)
        while cursor.position() <= end :
            if self.replaceTab:
                cursor.insertText(self.indentation)
                end+=len(self.indentation)
            else:
                cursor.insertText('\t')
                end+=1
            oldpos = cursor.position()
            cursor.movePosition(QTextCursor.NextBlock,QTextCursor.MoveAnchor)
            if cursor.position() == oldpos:
                break
        if not initcursor : cursor.endEditBlock()
        cursor.setPosition(pos,QTextCursor.MoveAnchor)
    def untab(self):
        if self.isReadOnly():
            return
        cursor = self.textCursor()
        beg = cursor.selectionStart()
        end = cursor.selectionEnd()
        pos = cursor.position()
        cursor.beginEditBlock()
        cursor.setPosition(beg,QTextCursor.MoveAnchor)
        cursor.movePosition(QTextCursor.StartOfBlock,QTextCursor.MoveAnchor)
        while cursor.position() <= end:
            m = cursor.movePosition(QTextCursor.NextCharacter,QTextCursor.KeepAnchor)
            if cursor.selectedText() == '\t':
                cursor.deleteChar()
            else:
                for i in range(len(self.indentation)-1):
                    b = cursor.movePosition(QTextCursor.NextCharacter,QTextCursor.KeepAnchor)
                    if not b : break
                if cursor.selectedText() == self.indentation:
                    cursor.removeSelectedText()                    
            end-=1
            cursor.movePosition(QTextCursor.Down,QTextCursor.MoveAnchor)
            cursor.movePosition(QTextCursor.StartOfBlock,QTextCursor.MoveAnchor)
        cursor.endEditBlock()
        cursor.setPosition(pos,QTextCursor.MoveAnchor)
    def hightlightError(self, lineno):
        if self.hasError:
            self.clearErrorHightlight()
        if lineno is None or not 1 <= lineno <= self.document().blockCount():
            return
        selection = QTextEdit.ExtraSelection()
        selection.cursor = QTextCursor(self.document().findBlockByNumber(lineno - 1))
        selection.format.setBackground(Qt.yellow)
        selection.format.setProperty(QTextFormat.FullWidthSelection, True)
        self.setExtraSelections([selection])
        self.sidebar.addMarkerAt(lineno, ErrorMarker)
        self.errorLine = lineno
        self.gotoLine(lineno)
        self.hasError = True

    def clearErrorHightlight(self):
        self.setExtraSelections([])
        if self.hasError and self.sidebar.hasMarkerTypeAt(self.errorLine, ErrorMarker):
            self.sidebar.removeMarkerTypeAt(self.errorLine, ErrorMarker)
        self.hasError = False

    def setEditionFontFamily(self,font):
        font.setPointSize( self.currentFont().pointSize() )
        self.setEditionFont(font)
    def setEditionFontSize(self,p):
        f = self.editionFont
        if self.editionFont is None:
            f = QFont(self.defaultEditionFont)
        f.setPointSize( p )
        self.setEditionFont(f)
    def setEditionFont(self,font):
        self.editionFont = font
        self.document().setDefaultFont(font)
    def isFontToDefault(self):
        if self.editionFont is None : return True
        return str(self.editionFont.family()) == str(self.defaultEditionFont.family()) and self.editionFont.pointSize() == self.defaultEditionFont.pointSize()
    def gotoLine(self,lineno):
        cursor = self.textCursor()
        cursor.setPosition(0)
        cursor.movePosition(QTextCursor.NextBlock,QTextCursor.MoveAnchor,lineno-1)
        self.setTextCursor(cursor)
        self.ensureCursorVisible()
    def gotoLineFromEdit(self):
        self.gotoLine(int(self.gotoEdit.text()))
    def setLineInEdit(self):
        self.gotoEdit.setText(str(self.textCursor().blockNumber()+1))
        self.gotoEdit.selectAll()
    def restoreSimuState(self,simu):
        if self.hasError:
            self.clearErrorHightlight()
        firstinit = simu.textdocument is None
        if firstinit:            
            simu.textdocument = self.document().clone()
        self.setLpyDocument(simu.textdocument, simu.backend.editor_mode)
        if firstinit:
            if self.editorMode == 'cpp':
                self.setPlainText(simu.code)
            else:
                self.clear()
                self.setText(simu.code)
        if not simu.cursor is None:
            self.setTextCursor(simu.cursor)
            self.horizontalScrollBar().setValue(simu.hvalue)
            self.verticalScrollBar().setValue(simu.vvalue)
        self.sidebar.restoreState(simu)
    def saveSimuState(self,simu):
        simu.code = self.getCode()
        if simu.textdocument is None:
            print('custom document clone')
            simu.textdocument = self.document().clone()
        simu.cursor = self.textCursor()
        simu.hvalue = self.horizontalScrollBar().value()
        simu.vvalue = self.verticalScrollBar().value()
        self.sidebar.saveState(simu)

    def getSourceText(self, document=None):
        # toPlainText() also converts non-breaking spaces and Unicode line separators.
        document = self.document() if document is None else document
        return document.toRawText().replace('\u2029', '\n')

    def getCode(self):
        if self.editorMode == 'cpp':
            return self.getSourceText()
        return str(self.toPlainText()).encode('iso-8859-1','replace').decode('iso-8859-1')

    def codeToExecute(self):
        cursor = self.textCursor()
        curpos = cursor.position()
        selbegin = cursor.selectionStart()
        selend   = cursor.selectionEnd()
        cursor.setPosition(selbegin)
        cursor.movePosition(QTextCursor.StartOfLine)
        cursor.setPosition(selend, QTextCursor.KeepAnchor)
        cursor.movePosition(QTextCursor.EndOfLine, QTextCursor.KeepAnchor)
        cmd = cursor.selectedText()
        if False : #len(cmd) > 0:
            lines = cmd.splitlines()
            fline = lines[0]
            nfline = fline.lstrip()
            torem = len(fline) - len(nfline)
            nlines = [l[torem:] for l in lines]
            cmd = '\n'.join(nlines)
        return cmd
