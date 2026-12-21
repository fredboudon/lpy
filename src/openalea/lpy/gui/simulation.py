from openalea.plantgl.gui.qt import qt
from openalea.lpy import *
from openalea.plantgl.all import PglTurtle, Viewer, Material, PyStrPrinter, eStatic, eAnimatedPrimitives, eAnimatedScene
from . import optioneditordelegate as oed
import os, re, shutil, sys, traceback
from abc import ABC, abstractmethod
from codecs import BOM_UTF8
from dataclasses import dataclass
from hashlib import sha256
from io import BytesIO, TextIOWrapper
from pathlib import Path
from tempfile import TemporaryDirectory
from time import monotonic, time
from typing import Callable, Optional
from .lpystudiodebugger import AbortDebugger
from openalea.lpy.lsysparameters.scalar import *
from openalea.lpy.lsysparameters.native import (
    graphic_parameters, parameter_overrides, parameters_from_runtime, read_parameters,
    set_graphic_parameter, sidecar_path, write_parameters,
)
import cProfile as profiling
from .lpyprofiling import *
from .lpytmpfile import *
from . import pymodulemonitoring as pm
from .studio_backend import StudioBackend, StudioBackendRegistry, StudioCapability


from openalea.plantgl.gui.qt.QtCore import QObject, QTimer, Signal
from openalea.plantgl.gui.qt.QtGui import QBrush, QColor, QFont, QIcon, QPainter, QPixmap, QStandardItem, QStandardItemModel
from openalea.plantgl.gui.qt.QtWidgets import QFileDialog, QLineEdit, QMessageBox


defaultcode = "Axiom: \n\nderivation length: 1\nproduction:\n\n\ninterpretation:\n\n\nendlsystem\n"

   
class AbstractSimulation(ABC):
    """Owns the Studio document. Adapters implement model and editor operations."""

    def __init__(self, lpywidget, index=0, fname=None, *, backend):
        self.lpywidget = lpywidget
        self.backend = backend
        self.alternate_adapters = {}
        self.index = index
        self._fname = fname
        self._tmpfname = None
        self.documentGeneration = 0
        self.compilationCache = None

        self.textedition = False
        self._edited = False
        self._oldedited = False

        self.code = backend.template
        self.editing_raw_source = False
        self.textdocument = None
        self.cursor = None
        self.optionModel = None
        self.optionDelegate = None

        self.readonly = False
        self._oldreadonly = False

        self.modulemonitor = pm.ModuleMonitor()
        self.tree = None
        self.nbiterations = 0
        self.timestep = 50
        self.autorun = False

    def tabbar(self):
        return self.lpywidget.documentNames

    def getFname(self) : return self._fname
    def setFname(self,value) :
        if self._fname != value:
            self.invalidateSource()
        self._fname = value
        self.tabbar().setTabText(self.index,self.getShortName())
    fname = property(getFname,setFname)

    def isEdited(self):
        return self._edited 
    def setEdited(self,value):
        self._edited = value
        self.lpywidget.printTitle()
        self.updateTabName()
    edited = property(isEdited,setEdited)

    def invalidateSource(self):
        self.documentGeneration += 1
        self.lpywidget.compilation.cancel(self)

    def textEdited(self):
        self.invalidateSource()
        self.textedition = True
        self._edited = True
        self.lpywidget.printTitle()
        self.updateTabName()
    def isTextEdited(self):
        r = self.textedition
        self.textedition = False
        self.lpywidget.printTitle()
        self.updateTabName()
        return r

    def isCurrent(self):
        return self.index == self.lpywidget.currentSimulationId
    def makeCurrent(self):
        self.lpywidget.changeDocument(self.index)

    def getShortName(self):
        if self._fname is None : return 'New'
        else : return os.path.splitext(os.path.basename(self.fname))[0]
    def getBaseName(self):
        if self._fname is None : return 'New'
        else : return os.path.basename(self.fname)
    def getFileName(self):
        return self._fname
    def getTabName(self):
        t = ''
        #if self.textedition:
        #    t += '*'
        if self.fname is None:
            t += 'New'
        else:
            t += os.path.splitext(os.path.basename(self.fname))[0]
        #if self._edited:
        #    t += '*'
        return t
    def generateIcon(self):
        from . import svnmanip
        if self.readonly is True:
            pixmap = QPixmap(":/images/icons/lock.png")
        elif self._edited:
            pixmap = QPixmap(":/images/icons/codefile-red.png")
        else:
            pixmap = QPixmap(":/images/icons/codefile.png")
        if not self.readonly and not self.fname is None and svnmanip.hasSvnSupport() :
            if svnmanip.isSvnFile(self.fname):
                status = svnmanip.svnFileTextStatus(self.fname)
                self.svnstatus = status
                if  status == svnmanip.modified:
                    pixmap2 = QPixmap(":/images/icons/svn-modified.png")
                elif status == svnmanip.normal:
                    pixmap2 = QPixmap(":/images/icons/svn-normal.png")
                elif status == svnmanip.conflicted:
                    pixmap2 = QPixmap(":/images/icons/svn-conflict.png")
                elif status == svnmanip.added:
                    pixmap2 = QPixmap(":/images/icons/svn-add.png")
                else:
                    pixmap2 = None
                if not pixmap2 is None:
                    painter = QPainter(pixmap);
                    painter.drawPixmap(pixmap.width()-pixmap2.width(),pixmap.height()-pixmap2.height(),pixmap2)
                    painter.end()
        icon = QIcon()
        icon.addPixmap(pixmap.scaledToHeight(32),QIcon.Normal,QIcon.Off)
        return icon
    def registerTab(self):
        #self.tabbar().insertTab(self.index, self.getTabName())
        self.tabbar().insertTab(self.index,self.generateIcon(),self.getTabName())
        
    def updateTabName(self, force = False):
        if self._oldedited != self._edited or self._oldreadonly != self.readonly:
            self._oldedited = self._edited
            self._oldreadonly = self.readonly
        self.tabbar().setTabIcon(self.index,self.generateIcon())
        self.tabbar().setTabText(self.index,self.getTabName())

    def getBackupName(self):
        if self.fname:
            return _named_backup_path(self.fname)
        if not self._tmpfname:
            self._tmpfname = getNewTmpLpyFile(self.backend.extension)
        return self._tmpfname

    def backupEditedCode(self):
        if not (self.lpywidget.codeBackupEnabled and self.isEdited()):
            return
        if self.isCurrent():
            self.saveState()
        backup = self.getBackupName()
        if not self.fname and not backup.endswith(self.backend.extension):
            # Keep the previous recovery file until the new backend's source is written.
            new_backup = getNewTmpLpyFile(self.backend.extension)
            self.saveRecovery(new_backup)
            self._tmpfname = new_backup
            if os.path.exists(backup):
                self.removeRecovery(backup)
        else:
            self.saveRecovery(backup)

    def saveRecovery(self, filename):
        self.saveToFile(filename)

    def removeRecovery(self, filename):
        remove_recovery_files(filename)

    def writeDocument(self, filename, previous_filename):
        self.saveToFile(filename)

    def close(self):
        if self._edited:
            if not self.isCurrent():
                self.makeCurrent()
            answer = QMessageBox.warning(self.lpywidget,self.getShortName(),"Do you want to save this document ?",
                                        QMessageBox.Save | QMessageBox.Discard | QMessageBox.Cancel, QMessageBox.Save)
            if answer == QMessageBox.Save:
                return self.save()
            elif answer == QMessageBox.Cancel:
                return False
            elif answer == QMessageBox.Discard:
                bckupname = self.getBackupName()
                if bckupname and os.path.exists(bckupname): self.removeRecovery(bckupname)
        return True

    def save(self):
        try:
            simulation = self.lpywidget.resolveEditedSimulation(self)
        except RuntimeError:
            self.lpywidget.graberror()
            return False
        if simulation is not self:
            return simulation.save()
        if not self.fname or self.readonly:
            return self.saveas()
        return self.saveNamedDocument(self.fname)

    def saveNamedDocument(self, filename):
        if self.isCurrent():
            self.saveState()
        backup = self.getBackupName()
        if os.path.exists(filename) and self.lpywidget.fileBackupEnabled:
            try:
                shutil.copy(filename, filename + '~')
            except OSError as error:
                print(f"Cannot create backup file {filename + '~'!r}: {error}")
        previous_filename = self.fname
        try:
            # Python's initialization printer resolves asset paths against the destination.
            self._fname = filename
            self.writeDocument(filename, previous_filename)
            mtime = os.stat(filename).st_mtime
        except (OSError, ValueError):
            self.lpywidget.graberror()
            return False
        finally:
            self._fname = previous_filename
        self.fname = filename
        self.mtime = mtime
        self.readonly = False
        self.lpywidget.statusBar().showMessage(f"Save file '{filename}'", 2000)
        self.lpywidget.appendInHistory(filename)
        self.updateRuntimeFilename()
        self.alternate_adapters.clear()
        self.setEdited(False)
        if self.isCurrent():
            os.chdir(os.path.dirname(filename))
            self.updateReadOnly()
        if os.path.exists(backup):
            try:
                self.removeRecovery(backup)
            except OSError as error:
                print(f"Cannot remove recovery file {backup!r}: {error}")
        return True

    def saveas(self):
        try:
            simulation = self.lpywidget.resolveEditedSimulation(self)
        except RuntimeError:
            self.lpywidget.graberror()
            return False
        if simulation is not self:
            return simulation.saveas()
        file_filter = self.backend.file_filter
        filename, selected_filter = QFileDialog.getSaveFileName(
            self.lpywidget, "Save L-Py model", self.fname or '.', f"{file_filter};;All Files (*)"
        )
        if not filename:
            return False
        append_extension = selected_filter == file_filter and not os.path.splitext(filename)[1]
        if append_extension:
            filename += self.backend.extension
        filename = os.path.abspath(filename)
        source = self.lpywidget.simulationSource(self)
        target, _ = STUDIO_BACKENDS.resolve_for_editor(source, filename)
        if target is not self.backend:
            self.lpywidget.errorMessage(
                f"Saving as '{filename}' selects {target.label}. "
                f"Choose a {self.backend.extension} file or add %language: {self.backend.language}."
            )
            return False
        if os.path.exists(filename):
            if not os.access(filename, os.W_OK):
                self.lpywidget.errorMessage(f"File '{filename}' is read-only.")
                return False
            if append_extension and QMessageBox.question(
                self.lpywidget, "Replace file", f"Replace '{filename}'?", QMessageBox.Yes | QMessageBox.No, QMessageBox.No,
            ) != QMessageBox.Yes:
                return False
        return self.saveNamedDocument(filename)

    def removeReadOnly(self):
        if not os.access(self.fname, os.W_OK):
            import stat
            st = os.stat(self.fname)[0]
            os.chmod(self.fname,st | stat.S_IWRITE)
            self.readonly = not os.access(self.fname, os.W_OK)
            self.updateTabName()
            if self.isCurrent():
                self.updateReadOnly()

    def setReadOnly(self):
        if os.access(self.fname, os.W_OK):
            import stat
            st = os.stat(self.fname)[0]
            os.chmod(self.fname,st ^ stat.S_IWRITE)
            self.readonly = not os.access(self.fname, os.W_OK)
            self.updateTabName()
            if self.isCurrent():
                self.updateReadOnly()

    def updateReadOnly(self):
        self.lpywidget.codeeditor.setReadOnly(self.readonly)
        self.lpywidget.materialed.setEnabled(not self.readonly)
        self.lpywidget.parametersTable.setEnabled(not self.readonly)
        self.lpywidget.scalarEditor.setEnabled(not self.readonly)
        self.lpywidget.animtimeSpinBox.setEnabled(not self.readonly)
        self.lpywidget.profileView.setEnabled(not self.readonly)
        self.lpywidget.descriptionEdit.setEnabled(not self.readonly)
        self.lpywidget.referenceEdit.setEnabled(not self.readonly)
        self.lpywidget.authorsEdit.setEnabled(not self.readonly)
        self.lpywidget.intitutesEdit.setEnabled(not self.readonly)
        self.lpywidget.copyrightEdit.setEnabled(not self.readonly)
        self.lpywidget.copyrightEdit.setEnabled(not self.readonly)
        for panel in self.lpywidget.getObjectPanels():
            panel.setEnabled(not self.readonly)

    def open(self, fname):
        fname = os.path.abspath(fname)
        backend, source, recovered, initialize = _read_document_source(self.lpywidget, fname)
        if backend is self.backend:
            self.loadFileSource(fname, source, recovered, initialize)
            self.alternate_adapters.clear()
            if self.isCurrent() and self.lpywidget.codeeditor.document() is self.textdocument:
                self.restoreState()
        else:
            if self.lpywidget.computationThread is not None:
                raise RuntimeError("Wait for the current model run before changing the document's language.")
            replacement = backend.simulation_type(self.lpywidget, self.index, backend=backend)
            replacement.loadFileSource(fname, source, recovered, initialize)
            self.lpywidget.replaceSimulation(self, replacement)

    def loadFileSource(self, fname, source, recovered, initialize):
        self._fname = fname
        self.readonly = not os.access(fname, os.W_OK)
        self.textedition = recovered
        self._edited = recovered
        self.mtime = os.stat(fname).st_mtime
        directory = os.getcwd()
        os.chdir(os.path.dirname(fname))
        try:
            self.loadSource(source, initialize)
        finally:
            if not self.isCurrent():
                os.chdir(directory)
        self.updateTabName()

    def loadRecoveredSource(self, filename, source, initialize):
        self.textedition = True
        self.setEdited(True)
        self.loadSource(source, initialize)
        self._tmpfname = filename

    def importtmpfile(self,fname):
        try:
            backend, source, initialize = _read_source(fname, fname)
            if backend is not self.backend:
                raise ValueError(f"{fname}: recovering a document with a different backend is unavailable")
            self.loadRecoveredSource(fname, source, initialize)
        except Exception:
            traceback.print_exc()

    def reload(self):
        if self.fname:
            try:
                self.open(self.fname)
            except (OSError, RuntimeError, ValueError):
                self.lpywidget.graberror()

    def adoptEditorState(self, previous, source):
        # The editor owns the QTextDocument and its undo history across a language change.
        for name in ('_fname', '_tmpfname', 'mtime', 'readonly', 'textdocument', 'cursor',
                     'hvalue', 'vvalue', 'markersState'):
            if hasattr(previous, name):
                setattr(self, name, getattr(previous, name))
        self.code = source
        self.textedition = True
        self._edited = True

    def setAnimationTimeStep(self, seconds):
        return False

    def loadSource(self, source, initialize):
        self.editing_raw_source = not initialize
        if initialize:
            self.opencode(source)
        else:
            self.setSourceText(source)

    def setSourceText(self, source):
        self.invalidateSource()
        self.code = source
        if self.textdocument is not None:
            watch = self.lpywidget.textEditionWatch
            self.lpywidget.textEditionWatch = False
            try:
                self.textdocument.setPlainText(source)
            finally:
                self.lpywidget.textEditionWatch = watch

    def setTree(self, tree, iterations, timing=None, plottiming=None):
        self.tree = tree
        self.nbiterations = iterations
        message = f'Nb Iterations : {iterations}'
        if timing is not None:
            message += f" in {round(timing, 3)} sec."
        if plottiming is not None:
            message += f" Plot in {round(plottiming, 3)} sec."
        self.lpywidget.statusBar().showMessage(message)
        if self.lpywidget.interpreter is not None and StudioCapability.EXECUTE_IN_SHELL in self.backend.capabilities:
            self.lpywidget.interpreter.locals['lstring'] = tree

    def getOptimisationLevel(self):
        return 0

    def errorDiagnostic(self, error):
        return None, None

    @abstractmethod
    def opencode(self, txt):
        """Install the source and restore the adapter's model parameters."""

    @abstractmethod
    def saveToFile(self, fname):
        """Write the document in the backend's source format."""

    @abstractmethod
    def updateRuntimeFilename(self):
        """Update the model's diagnostic path after saving."""

    @abstractmethod
    def restoreState(self):
        """Restore the shared widgets from this document."""

    @abstractmethod
    def saveState(self):
        """Save the shared widgets' state in this document."""

    @abstractmethod
    def isDefault(self):
        """Report whether this is an untouched new document."""

    def pre_run(self,task):
        pass
    def run(self, task):
        pass
    def post_run(self,task):
        pass
    def animate(self,task):
        pass
    def pre_animate(self,task):
        pass
    def post_animate(self,task):
        pass
    def pre_step(self,task):
        pass
    def step(self,task):
        pass
    def post_step(self,task):
        pass
    def iterate(self,task,n = None):    
        pass
    def debug(self):
        pass
    def rewind(self):
        pass
    def stepInterpretation(self,task):
        pass        
    def pre_stepInterpretation(self,task):
        pass
    def post_stepInterpretation(self,task):
        pass
    def profile(self,task):
        pass
    def pre_profile(self,task):
        pass
    def post_profile(self,task):
        pass
        
    def clear(self):
        pass

    def cancel(self):
        pass

    def cleanup(self):
        pass

    def monitorfile(self):
        if hasattr(self, 'monitoring'):
            return
        self.monitoring = True
        try:
            if self.fname is not None:
                if not os.path.exists(self.fname):
                    answer = QMessageBox.warning(self.lpywidget,"Removed file","File '"+os.path.basename(self.fname)+"' do not exists anymore. Do you want to keep it in editor ?",QMessageBox.Yes,QMessageBox.No)
                    if answer == QMessageBox.No:
                        self.lpywidget.closeDocument(self.index)
                elif os.stat(self.fname).st_mtime > self.mtime:
                    answer = QMessageBox.warning(self.lpywidget,"File has changed","File '"+os.path.basename(self.fname)+"' has changed on disk. Do you want to reload it ?",QMessageBox.Yes,QMessageBox.No)
                    if answer == QMessageBox.Yes:
                        self.reload()
                    else:
                        self.mtime = os.stat(self.fname).st_mtime + 1
                self.updateSvnStatus()
        except (OSError, RuntimeError, ValueError):
            self.lpywidget.graberror()
        finally:
            del self.monitoring

    def updateSvnStatus(self):
        from . import svnmanip
        if svnmanip.hasSvnSupport():
            if (not hasattr(self,'svnstatus') and svnmanip.isSvnFile(self.fname)) or (hasattr(self,'svnstatus') and svnmanip.svnFileTextStatus(self.fname) != self.svnstatus):
                self.updateTabName(force=True)

    def svnUpdate(self):
        from . import svnmanip
        hasupdated = svnmanip.svnUpdate(self.fname,self.lpywidget)
        if hasupdated: self.reload()
        self.updateSvnStatus()
        
    def svnIsUpToDate(self):
        from . import svnmanip
        svnmanip.svnIsUpToDate(self.fname,self.lpywidget)
        self.updateSvnStatus()
        
    def svnAdd(self):
        from . import svnmanip
        svnmanip.svnFileAdd(self.fname)
        self.updateSvnStatus()
        
    def svnRevert(self):
        from . import svnmanip
        svnmanip.svnFileRevert(self.fname)
        self.reload()
        self.updateSvnStatus()
        
    def svnCommit(self):
        from . import svnmanip
        svnmanip.svnFileCommit(self.fname, None, self.lpywidget)
        self.updateSvnStatus()

class LpySimulation (AbstractSimulation):
    def __init__(self, lpywidget, index=0, fname=None, *, backend=None):
        super().__init__(lpywidget, index, fname, backend=backend or PYTHON_BACKEND)
        self.lsystem = Lsystem()

        self.firstView = True
        self.iterateStep = None

        self.desc_items = {'__authors__'    : '' ,
                          '__institutes__'  : '' ,
                          '__copyright__'   : '' ,
                          '__description__' : '' ,
                          '__references__'  : '' }

        self.visualparameters = [({'name':'Panel 1'},[])]
        self.scalars = []
        self.scalarEditState = None
        self.keepCode_1_0_Compatibility = True

        if not fname is None:
            self.open(fname)
        else:
            self.setFname(None)

    def isDefault(self):
        if self.isCurrent():
            self.saveState()
        if not self.fname is None : return False
        if self.code != self.backend.template : return False
        if self.textedition == True : return False
        if self._edited == True: return False
        for i in self.desc_items.values():
            if len(i) > 0:
                return False
        ini = self.getInitialisationCode()
        return not len(ini) > 0

    def restoreState(self):
        self.lpywidget.textEditionWatch = False
        te, tf = self.textedition, self._edited
        self.lpywidget.codeeditor.restoreSimuState(self)
        if self.optionModel is None:
            self.initializeParametersTable()
        self.lpywidget.parametersTable.setModel(self.optionModel)
        self.lpywidget.parametersTable.setItemDelegateForColumn(1,self.optionDelegate)
        self.textedition, self._edited = te, tf
        for key,editor in self.lpywidget.desc_items.items():
            editor.setText(self.desc_items[key])
        self.lpywidget.setTimeStep(self.lsystem.context().animation_timestep)
        self.lpywidget.materialed.setTurtle(self.lsystem.context().turtle)
        #self.lpywidget.functionDock.setFunctions(self.functions)
        #self.lpywidget.curveDock.setCurves(self.curves)
        self.lpywidget.setObjectPanelNb(len(self.visualparameters))
        for panel,data in zip(self.lpywidget.getObjectPanels(),self.visualparameters):
            panelinfo,objects = data
            panel.setInfo(panelinfo)
            panel.setObjects(objects)
        self.lpywidget.scalarEditor.setRuntimeMode(False)
        self.lpywidget.runtimeObjectEditor.setParameters({})
        self.lpywidget.scalarEditor.setScalars(self.scalars)
        if not self.lpywidget.interpreter is None:
            self.lpywidget.interpreter.locals['lstring'] = self.tree
            self.lpywidget.interpreter.locals['lsystem'] = self.lsystem
        self.lpywidget.printTitle()
        self.lpywidget.setTimeStep(self.lsystem.context().animation_timestep)
        if self.tabbar().currentIndex() != self.index:
            self.tabbar().setCurrentIndex(self.index)
        self.lpywidget.textEditionWatch = True
        if not self.fname is None:
            os.chdir(os.path.dirname(self.fname))
        self.lpywidget.actionAutoRun.setChecked(self.autorun)
        self.updateReadOnly()
        #if not self.lsystem.isCurrent() : self.lsystem.makeCurrent()

    def saveState(self):
        #if self.lsystem.isCurrent() :self.lsystem.done()
        self.lpywidget.codeeditor.saveSimuState(self)
        for key,editor in self.lpywidget.desc_items.items():
            if type(editor) == QLineEdit:
                self.desc_items[key] = editor.text()
            else:
                self.desc_items[key] = editor.toPlainText().encode('iso-8859-1','replace').decode('iso-8859-1')
        #self.functions = self.lpywidget.functionpanel.getFunctions()
        #self.curves = self.lpywidget.curvepanel.getCurves()
        self.visualparameters = [(panel.getInfo(),panel.getObjects()) for panel in self.lpywidget.getObjectPanels()]
        self.scalars = self.lpywidget.scalarEditor.getScalars()

    def initializeParametersTable(self):
        self.optionModel = QStandardItemModel(0, 1)
        self.optionModel.setHorizontalHeaderLabels(["Parameter", "Value" ])
        options = self.lsystem.context().options
        self.optionDelegate = oed.OptionEditorDelegate()
        category = None
        categoryItem = None
        indexitem = 0
        for i in range(len(options)):
            option = options[i]
            if option.category != category:
                category = option.category
                sc = QStandardItem(category)
                sc.setEditable(False)
                sc.setBackground(QBrush(QColor(172,168,153)))
                sc.setForeground(QBrush(QColor(255,255,255)))
                qf = QFont()
                qf.setBold(True)
                sc.setFont(qf)
                self.optionModel.setItem(indexitem, 0, sc)
                sc = QStandardItem()
                sc.setEditable(False)
                sc.setBackground(QBrush(QColor(172,168,153)))
                sc.setForeground(QBrush(QColor(255,255,255)))
                self.optionModel.setItem(indexitem, 1, sc)
                indexitem += 1
            si = QStandardItem(option.name)
            si.setToolTip(option.comment)
            si.setEditable(False)
            self.optionModel.setItem(indexitem, 0, si)
            si = QStandardItem(option.currentValue())
            si.option = option
            self.optionModel.setItem(indexitem, 1, si)
            indexitem += 1
        self.optionModel.itemChanged.connect(self.textEdited) # QObject.connect(self.optionModel,SIGNAL('itemChanged(QStandardItem*)'),self.textEdited)



    def saveToFile(self, fname):
        with open(fname, 'w') as stream:
            stream.write(self.code)
            if not self.editing_raw_source:
                initcode = self.getInitialisationCode()
                if initcode:
                    if not self.code.endswith('\n'):
                        stream.write('\n')
                    stream.write(initcode)

    def getStrFname(self):
        return self.fname.encode('iso-8859-1','replace').decode('iso-8859-1')

    def updateRuntimeFilename(self):
        self.lsystem.filename = self.getStrFname()

    def setAnimationTimeStep(self, seconds):
        if self.lsystem:
            self.lsystem.context().animation_timestep = seconds
            return True
        return False

    def getTimeStep(self):
        return self.timestep*0.001

    def getOptimisationLevel(self):
        return self.lsystem.context().options.find('Optimization').selection

    def adoptEditorState(self, previous, source):
        super().adoptEditorState(previous, source)
        # Keep a visible legacy block verbatim until the next successful open.
        self.editing_raw_source = LpyParsing.InitialisationBeginTag in source

    def updateLsystemCode(self):
        self.backupEditedCode()
        #self.modulemonitor.reloadall()
        #mw = pm.ModuleMonitorWatcher(self.modulemonitor)
        self.lsystem.clear()
        if self.fname:
            self.lsystem.filename = self.getStrFname()
        self.code = self.lpywidget.codeeditor.getCode()
        lpycode = self.code
        if not self.editing_raw_source:
            lpycode += '\n' + self.getInitialisationCode(False)
        res = self.lsystem.set(lpycode,{},self.lpywidget.showPyCode)
        if not res is None: print(res)

    def getFutureInitialisationCode(self,withall=True):
        from openalea.lpy.simu_environ import getInitialisationCode
        if self.fname and len(self.fname) > 0:
            reference_dir = os.path.abspath(os.path.dirname(self.getStrFname()))
        else :
            reference_dir = None
        return getInitialisationCode(self.lsystem.context(),
                                     self.scalars,
                                     self.visualparameters,
                                     self.desc_items,
                                     simplified = not withall,
                                     keepCode_1_0_Compatibility= self.keepCode_1_0_Compatibility,
                                     referencedir=reference_dir)

    def getInitialisationCode(self,withall=True):
        code = self.initialisationFunction(withall)
        code += self.creditsCode()
        if len(code) > 0:
            code = LpyParsing.InitialisationBeginTag+'\n\n'+'__lpy_code_version__ = '+str(1.1)+'\n\n'+code
        return code

    def initialisationFunction(self, withall=True):
        header = "def "+LsysContext.InitialisationFunctionName+"(context):\n"
        init_txt = ''
        if withall:
            defaultlist = PglTurtle().getColorList()
            currentlist = self.lsystem.context().turtle.getColorList()
            nbdefault = len(defaultlist)
            nbcurrent = len(currentlist)
            firstcol = True
            defaultmat = Material('default')
            printer = PyStrPrinter()
            printer.pglnamespace = 'pgl'
            printer.indentation = '\t'
            printer.indentation_increment = '\t'
            printer.line_between_object = 0
            if self.fname and len(self.fname) > 0:
                printer.reference_dir = os.path.abspath(os.path.dirname(self.getStrFname()))
                #print printer.reference_dir
            for i in range(nbcurrent):
                cmat = currentlist[i]
                if ( (i >= nbdefault) or 
                    (cmat.isTexture()) or
                    (not cmat.isSimilar(defaultlist[i])) or 
                    (cmat.name != defaultlist[i].name)):
                    if cmat.isTexture() or not cmat.isSimilar(defaultmat):
                        if firstcol :
                            init_txt += "\timport openalea.plantgl.all as pgl\n"
                            firstcol = False
                        cmat.name = 'Color_'+str(i)
                        cmat.apply(printer)
                        init_txt += printer.str()
                        printer.clear()
                        init_txt += '\tcontext.turtle.setMaterial('+repr(i)+','+str(cmat.name)+')\n'
            if not self.lsystem.context().is_animation_timestep_to_default():
                init_txt += '\tcontext.animation_timestep = '+str(self.getTimeStep())+'\n'           
            options = self.lsystem.context().options
            for i in range(len(options)):
                if not options[i].isToDefault():
                    init_txt += '\tcontext.options.setSelection('+repr(options[i].name)+','+str(options[i].selection)+')\n'
        if len(self.scalars):
            init_txt += '\tscalars = '+str([i.totuple() for i in self.scalars])+'\n'
            init_txt += '\tcontext["__scalars__"] = scalars\n'
            init_txt += '\tfor s in scalars:\n\t\tif not s[1] == "Category" : context[s[0]] = s[2]\n'
        def emptyparameterset(params):
            for panel,data in params:
                if len(data) > 0: return False
            return True
        if not emptyparameterset(self.visualparameters) :
            intialized_managers = {}
            panelid = 0
            for panelinfo,objects in self.visualparameters:
                if panelinfo.get('active',True) or withall:
                    for manager,obj in objects:
                        if manager not in intialized_managers:
                            intialized_managers[manager] = True
                            init_txt += manager.initWriting('\t') 
                        init_txt += manager.writeObject(obj,'\t')
                    init_txt += '\tpanel_'+str(panelid)+' = ('+repr(panelinfo)+',['+','.join(['('+repr(manager.typename)+','+manager.getName(obj)+')' for manager,obj in objects])+'])\n'
                panelid += 1    
            init_txt += '\tparameterset = ['
            panelid = 0
            for panelinfo,objects in self.visualparameters:
                if panelinfo.get('active',True) or withall:
                    init_txt += 'panel_'+str(panelid)+','
                panelid += 1
            init_txt += ']\n'
            if withall and self.keepCode_1_0_Compatibility:
                init_txt += '\tcontext["__functions__"] = ['
                for panelinfo,objects in self.visualparameters:
                    if panelinfo.get('active',True):
                        for manager,obj in objects:
                            if manager.typename == 'Function':
                                init_txt += '('+repr(manager.getName(obj))+','+manager.getName(obj)+'),'
                init_txt += ']\n'
                init_txt += '\tcontext["__curves__"] = ['
                for panelinfo,objects in self.visualparameters:
                    if panelinfo.get('active',True):
                        for manager,obj in objects:
                            if manager.typename == 'Curve2D':
                                init_txt += '('+repr(manager.getName(obj))+','+manager.getName(obj)+'),'
                init_txt += ']\n'
                
            init_txt += '\tcontext["__parameterset__"] = parameterset\n'
            for panelinfo,objects in self.visualparameters:
                if panelinfo.get('active',True):
                    for manager,obj in objects:
                        init_txt += '\tcontext["'+manager.getName(obj)+'"] = '+manager.writeObjectToLsysContext(obj) + '\n'
        if len(init_txt) > 0:
            return header+init_txt
        else:
            return '' 

    def creditsCode(self):
        txt = ''
        for key,value in self.desc_items.items():             
            if len(value) > 0:
                txt += key+' = '+repr(str(value))+'\n'
        return txt

    def importcpfgproject(self,fname):
        from openalea.lpy.cpfg_compat.cpfg2lpy import translate_obj
        self.textedition = True
        self.setEdited(True)
        try:
            lpycode = translate_obj(fname)
            self.loadSource(lpycode, initialize=True)
        except:
            exc_info = sys.exc_info()
            traceback.print_exception(*exc_info)

    def opencode(self,txt):
        txts = txt.split(LpyParsing.InitialisationBeginTag)
        self.code = txts[0]
        if len(txts) == 2:
            context = self.lsystem.context()
            try:
                init = context.initialiseFrom(LpyParsing.InitialisationBeginTag+txts[1])
            except:
                exc_info = sys.exc_info()
                traceback.print_exception(*exc_info)
                init = None
            if context.InitialisationFunctionName in context:
                del context[context.InitialisationFunctionName]
            for key in self.desc_items:
                if key in context:
                    self.desc_items[key] = context[key]
                    if init is None:
                        init = True
                else:
                    self.desc_items[key] = ''
            from .objectmanagers import get_managers
            managers = get_managers()
            self.visualparameters = []
            lpy_code_version = 1.0
            if '__lpy_code_version__' in context:
                lpy_code_version = context['__lpy_code_version__']
            if '__functions__' in context and lpy_code_version <= 1.0 :
                functions = context['__functions__']
                for n,c in functions: c.name = n
                funcmanager = managers['Function']
                self.visualparameters += [ ({'name':'Functions'}, [(funcmanager,func) for n,func in functions]) ]
            if '__curves__' in context and lpy_code_version <= 1.0 :
                curves = context['__curves__']
                for n,c in curves: c.name = n
                curvemanager = managers['Curve2D']
                self.visualparameters += [ ({'name':'Curve2D'}, [(curvemanager,curve) for n,curve in curves]) ]
            if '__scalars__' in context:
                scalars = context['__scalars__']   
                self.scalars = [ ProduceScalar(v) for v in scalars ]
            if '__parameterset__' in context:
                def checkinfo(info):    
                    if type(info) == str:
                        return {'name':info}
                    return info
                parameterset = context['__parameterset__']
                parameterset = [ (checkinfo(panelinfo), [(managers[typename],obj) for typename,obj in objects]) for panelinfo,objects in parameterset]
                self.visualparameters += parameterset
            if init is None:
                import warnings
                warnings.warn('initialisation failed')
        else:
            for key in self.desc_items:
                self.desc_items[key] = ''
        self.setSourceText(self.code)

    def pre_run(self,task):
        self.lpywidget.viewer.start()
        self.lpywidget.viewer.setAnimation(eStatic if self.firstView or task.fitRunView else eAnimatedPrimitives)

    def run(self,task):
        dl = self.lsystem.derivationLength
        timing = time()
        task.result = self.lsystem.derive(dl)
        task.timing = time() - timing
        task.dl = self.lsystem.getLastIterationNb()

    def post_run(self,task):
        if hasattr(task,'result'):
            self.firstView = False
            plottiming = time()
            self.lsystem.plot(task.result,True)
            plottiming = time() - plottiming
            self.setTree(task.result,task.dl,task.timing,plottiming)
            if self.lpywidget.displayMetaInfo and not self.autorun and  '__description__' in self.lsystem.context():
                self.lpywidget.viewer.showMessage(self.lsystem.context()['__description__'],5000)

    def animate(self,task):
        edition = self.isTextEdited()
        nbiter = self.nbiterations
        dt = self.getTimeStep()
        dl = self.lsystem.derivationLength
        if self.firstView and task.fitAnimationView:
            nbiter = self.lsystem.context().get('initial_view',dl)
            self.lsystem.plot(self.lsystem.derive(nbiter),True)
            self.firstView = False
            self.lpywidget.viewer.setAnimation(eAnimatedPrimitives)
            print('eAnimatedPrimitives')

        timing = time()
        make_animation = self.lsystem.animate 
        if hasattr(task,'recording') :
            def record(*args):
                # removing dt arg
                args = list(args)
                if len(args) == 4: args.pop(1)
                else: args.pop(0)
                args.append(task.recording_suffix)
                self.lsystem.record(task.recording,*args)
            make_animation = record
        if (not edition) and (not self.tree is None) and (0 < nbiter < dl):
            task.result = make_animation(self.tree,dt,nbiter,dl-nbiter)
        else:
            task.result = make_animation(dt,dl)
        task.timing = time() - timing
        task.dl = self.lsystem.getLastIterationNb()

    def pre_animate(self,task):
        if self.isTextEdited() or self.lsystem.empty() or self.nbiterations == 0 or self.nbiterations >= self.lsystem.derivationLength:
            self.updateLsystemCode()
        self.lpywidget.viewer.start()
        self.lpywidget.viewer.setAnimation(eStatic if (self.firstView and task.fitAnimationView) else eAnimatedPrimitives)

    def post_animate(self,task):
        if hasattr(task,'result'):
            self.setTree(task.result,task.dl,task.timing)

    def pre_step(self,task):
        if self.isTextEdited() or self.lsystem.empty() or not self.tree or self.nbiterations >= self.lsystem.derivationLength:
            self.updateLsystemCode()
            self.nbiterations = 0
            self.tree = self.lsystem.axiom
            task.done = True
        else: task.done = False

    def step(self,task):
        if not task.done and self.nbiterations < self.lsystem.derivationLength:
            timing = time()
            task.result = self.lsystem.derive(self.tree,self.nbiterations,1)
            task.timing = time() - timing
            task.dl = self.lsystem.getLastIterationNb()
        else:
            task.dl = 0
            task.timing = 0
            task.result = self.lsystem.axiom

    def post_step(self,task):
        if hasattr(task,'result'):
            self.setTree(task.result,task.dl,task.timing)
            self.lsystem.plot(self.tree,True)
            self.firstView = False

    def iterate(self,task,n = None):    
        timing = time()
        task.result = self.lsystem.derive(self.tree,self.nbiterations,self.iterateStep)        
        task.timing = time() - timing
        task.dl = self.lsystem.getLastIterationNb()

    def debug(self):
        self.lsystem.setDebugger(self.lpywidget.debugger)
        try:
            if self.isTextEdited() or self.lsystem.empty() or not self.tree:
                self.updateLsystemCode()
                self.setTree(self.lsystem.derive(self.lsystem.axiom,0,1),1)
            else:
                if self.nbiterations < self.lsystem.derivationLength:
                    self.setTree(self.lsystem.derive(self.tree,self.nbiterations,1),self.nbiterations+1)
                else:
                    self.setTree(self.lsystem.derive(self.lsystem.axiom,0,1),1)
        except AbortDebugger as e :
            self.lsystem.clearDebugger()            
            return
        except :
            self.lsystem.clearDebugger()
            raise
        self.lsystem.clearDebugger()
        self.lsystem.plot(self.tree,True)
        self.firstView = False

    def rewind(self):
        self.updateLsystemCode()
        self.isTextEdited()
        self.setTree(self.lsystem.axiom,0)
        self.lsystem.plot(self.tree)

    def pre_stepInterpretation(self,task):
        if self.isTextEdited() or self.lsystem.empty() or not self.tree:
            self.updateLsystemCode()
            self.nbiterations = 0
            self.tree = self.lsystem.axiom
        self.lpywidget.viewer.start()
        self.lpywidget.viewer.setAnimation(eAnimatedScene)

    def stepInterpretation(self,task):
        if self.tree:
            self.lsystem.stepInterpretation(self.tree)
        else:
            self.lsystem.stepInterpretation(self.lsystem.axiom)
            task.dl = 0
            task.result = self.lsystem.axiom

    def post_stepInterpretation(self,task):
        if hasattr(task,'result'):
            self.setTree(task.result,task.dl)
            self.firstView = False

    def profile(self,task):
        edition = self.isTextEdited()
        nbiter = self.nbiterations
        dl = self.lsystem.derivationLength
        timing = time()
        profile = profiling.Profile()
        def run():
            if task.mode == AnimatedProfiling:
                task.result = self.lsystem.animate(0,dl) 
            else:
                task.result = self.lsystem.derive(dl) 
                if task.mode == ProfilingWithFinalPlot:
                    self.lsystem.plot(task.result,True)
        profile.enable()
        run()
        profile.disable()
        task.profile_stats = profile.getstats()
        task.timing = time() - timing
        task.dl = self.lsystem.getLastIterationNb()

    def pre_profile(self,task):
        if self.isTextEdited() or self.lsystem.empty() :
            self.updateLsystemCode()
        self.lpywidget.viewer.start()
        self.lpywidget.viewer.animation(True)
        
    def post_profile(self,task):
        if hasattr(task,'result'):
            self.setTree(task.result,task.dl,task.timing)
        rt = self.lsystem.get_rule_fonction_table()
        drawProfileTable(task.profileView,task.profile_stats,rt,task.timing,self.fname,self.lpywidget)

    def clear(self):
        self.lsystem.clear()
        self.setTree(None,0)

    def cancel(self):
        self.lsystem.early_return = True
        
    def cleanup(self):
        self.lsystem.forceRelease()
        self.lsystem.clear()


@dataclass
class _CppExecution:
    model: LsystemCpp
    on_done: Callable[[], None]
    timer: Optional[QTimer] = None
    parameters: Optional[tuple] = None


class CppSimulation(AbstractSimulation):
    """Edit a C++ model and publish results from the Qt thread."""

    def __init__(self, lpywidget, index=0, *, backend):
        super().__init__(lpywidget, index, backend=backend)
        self.lsystem = LsystemCpp()
        self.material_preview = PglTurtle()
        self.firstView = True
        self._execution = None
        self.runtimeParameters = None
        self.parameterEdits = {}
        self.parameterFileState = None
        self.parameterGeneration = None
        self.configuredRuntimeParameters = None
        self.parameterRecovery = None
        self.recoveryDestinationState = None

    def opencode(self, source):
        self.setSourceText(source)

    def saveToFile(self, filename):
        with open(filename, 'w', encoding='utf-8', newline='\n') as stream:
            stream.write(self.code)

    def loadFileSource(self, fname, source, recovered, initialize):
        super().loadFileSource(fname, source, recovered, initialize)
        backup = _named_backup_path(fname)
        self.resetParameterState(backup if recovered and sidecar_path(backup).exists() else None)

    def loadRecoveredSource(self, filename, source, initialize):
        super().loadRecoveredSource(filename, source, initialize)
        self.resetParameterState(filename if sidecar_path(filename).exists() else None)

    def resetParameterState(self, recovery):
        self.parameterRecovery = recovery
        self.recoveryDestinationState = None
        if recovery and self.fname:
            try:
                self.recoveryDestinationState = self.parameterState(self.fname)
            except OSError:
                # A save over the original must read and compare its companion.
                pass
        self.parameterFileState = None
        self.parameterGeneration = None
        self.configuredRuntimeParameters = None
        self.parameterEdits.clear()
        self.runtimeParameters = None

    @staticmethod
    def parameterState(filename):
        if not filename:
            return None, None
        path = sidecar_path(filename)
        try:
            return path, sha256(path.read_bytes()).digest()
        except FileNotFoundError:
            return path, None

    def configuredParameters(self, filename):
        filename = self.parameterRecovery or filename
        state = self.parameterState(filename)
        if self.parameterEdits and state != self.parameterFileState:
            raise ValueError(f"{state[0]} changed on disk while runtime parameters were edited. "
                             "Use Save As to keep the edited values, or reload the document.")
        parameters = read_parameters(filename) if filename else None
        if state != self.parameterState(filename):
            raise ValueError(f"{state[0]} changed while being read. Retry the operation.")
        return parameters, state

    def saveNamedDocument(self, filename):
        filename = os.fspath(filename)
        if filename != self.fname and os.path.lexists(sidecar_path(filename)):
            if QMessageBox.question(
                self.lpywidget, "Replace runtime parameters",
                f"Replace the parameter companion '{sidecar_path(filename)}'?",
                QMessageBox.Yes | QMessageBox.No, QMessageBox.No,
            ) != QMessageBox.Yes:
                return False
        return super().saveNamedDocument(filename)

    def writeDocument(self, filename, previous_filename):
        save_parameters = self.parameterEdits or self.parameterRecovery or filename != previous_filename
        if not save_parameters:
            self.saveToFile(filename)
            return
        destination_state = self.parameterState(filename)
        if (self.parameterRecovery and filename == previous_filename
                and self.recoveryDestinationState != destination_state):
            raise ValueError(f"{destination_state[0]} changed after recovery. "
                             "Use Save As to keep the recovered parameters separately.")
        if filename != previous_filename and self.parameterEdits:
            # Save As can keep edited values without touching an external
            # change at the original path.
            configured = self.configuredRuntimeParameters
        else:
            configured, _ = self.configuredParameters(previous_filename)
        parameters = self.parametersToSave(configured) if self.parameterEdits else configured
        destination, _ = destination_state
        if destination.exists() and not os.access(destination, os.W_OK):
            raise OSError(f"{destination}: read-only parameter companion")
        # Validate and serialize before writing the source. Keep replacement
        # on the same filesystem so readers always see complete JSON.
        with TemporaryDirectory(dir=destination.parent) as temp:
            staged_path = None
            if parameters is not None:
                staged_path = write_parameters(os.path.join(temp, "parameters"), parameters)
                if destination.exists():
                    os.chmod(staged_path, os.stat(destination).st_mode & 0o777)
            if self.parameterState(filename) != destination_state:
                raise ValueError(f"{destination} changed while preparing the save. Retry the operation.")
            self.publishDocumentFiles(filename, destination, staged_path)
        self.parameterRecovery = None
        self.recoveryDestinationState = None
        self.parameterEdits.clear()
        self.parameterFileState = self.parameterState(filename)
        self.configuredRuntimeParameters = parameters

    def publishDocumentFiles(self, filename, destination, staged_path):
        previous_source = Path(filename)
        previous_content = previous_source.read_bytes() if previous_source.exists() else None
        try:
            self.saveToFile(filename)
            if staged_path is not None:
                os.replace(staged_path, destination)
            else:
                destination.unlink(missing_ok=True)
        except OSError as error:
            # The two paths are independent filesystem entries. If committing
            # the companion fails, restore the source to match it.
            try:
                if previous_content is None:
                    previous_source.unlink(missing_ok=True)
                else:
                    previous_source.write_bytes(previous_content)
            except OSError as rollback_error:
                raise OSError(f"{error}. Cannot restore '{filename}': {rollback_error}") from error
            raise

    def parametersToSave(self, configured):
        # Persist only previously configured names and explicit widget edits.
        # Undeclared overrides can then be diagnosed without freezing future defaults.
        explicit = parameter_overrides(configured).keys() | self.parameterEdits.keys()
        parameters = parameters_from_runtime(self.lsystem.runtimeParameters(), configured)
        for category in parameters.categories.values():
            for values in (category.scalars, category.items):
                for name in tuple(values):
                    if name not in explicit:
                        del values[name]
        return parameters

    def saveRecovery(self, filename):
        if self.parameterEdits:
            # Recovery preserves the last accepted editor state even when the
            # external companion has since changed or become unreadable.
            write_parameters(filename, self.parametersToSave(self.configuredRuntimeParameters))
        elif self.parameterRecovery and os.fspath(filename) != self.parameterRecovery:
            shutil.copyfile(sidecar_path(self.parameterRecovery), sidecar_path(filename))
        self.saveToFile(filename)

    def updateRuntimeFilename(self):
        # A compiled model retains the source path it was prepared with.
        pass

    def isDefault(self):
        if self.isCurrent():
            self.saveState()
        return self.fname is None and not self.isEdited() and self.code == self.backend.template

    def saveState(self):
        self.lpywidget.codeeditor.saveSimuState(self)

    def restoreState(self):
        widget = self.lpywidget
        watch = widget.textEditionWatch
        widget.textEditionWatch = False
        try:
            widget.codeeditor.restoreSimuState(self)
            widget.parametersTable.setModel(None)
            for editor in widget.desc_items.values():
                editor.clear()
            widget.setObjectPanelNb(0)
            widget.scalarEditor.setRuntimeMode(True)
            self.showRuntimeParameters()
            widget.materialed.setTurtle(self.material_preview)
            if widget.interpreter is not None:
                widget.interpreter.locals.pop('lsystem', None)
                widget.interpreter.locals.pop('lstring', None)
            widget.actionAutoRun.setChecked(self.autorun)
            widget.printTitle()
            if self.tabbar().currentIndex() != self.index:
                self.tabbar().setCurrentIndex(self.index)
            if self.fname:
                os.chdir(os.path.dirname(self.fname))
            widget.setTimeStep(int(self.timestep))
            self.updateReadOnly()
        finally:
            widget.textEditionWatch = watch

    def updateReadOnly(self):
        widget = self.lpywidget
        widget.codeeditor.setReadOnly(self.readonly)
        widget.animtimeSpinBox.setEnabled(True)
        self.updateParameterEditor(not widget.isRunning())
        for editor in (widget.parametersTable, widget.materialed,
                       widget.profileView, *widget.desc_items.values()):
            editor.setEnabled(False)

    def showRuntimeParameters(self):
        parameters = self.runtimeParameters
        self.lpywidget.scalarEditor.setScalars(parameters.get_scalar_list() if parameters is not None else [])
        self.lpywidget.runtimeObjectEditor.setParameters(graphic_parameters(parameters))

    def textEdited(self):
        super().textEdited()
        self.updateParameterEditor(False)

    def updateParameterEditor(self, idle):
        has_values = self.runtimeParameters is not None and bool(self.runtimeParameters.get_scalars())
        current_schema = self.parameterGeneration == self.documentGeneration
        editable = idle and current_schema and not self.readonly
        self.lpywidget.scalarEditor.setEnabled(editable and has_values)
        self.lpywidget.runtimeObjectEditor.setEnabled(editable)

    def editRuntimeParameter(self, scalar):
        old_value = self.lsystem.runtimeParameter(scalar.name)
        if self.readonly or self.lpywidget.isRunning() or self.parameterGeneration != self.documentGeneration:
            scalar.value = old_value
            return
        try:
            if self.parameterState(self.parameterRecovery or self.fname) != self.parameterFileState:
                raise ValueError("The parameter companion changed on disk. Run the model to refresh the controls.")
            self.lsystem.setRuntimeParameter(scalar.name, scalar.value)
            value = self.lsystem.runtimeParameter(scalar.name)
            if isinstance(scalar, (IntegerScalar, FloatScalar)) and not scalar.minvalue <= value <= scalar.maxvalue:
                self.lsystem.setRuntimeParameter(scalar.name, old_value)
                raise ValueError(f"{scalar.name}: the C++ value rounds outside the companion's range.")
        except (OSError, RuntimeError, ValueError, OverflowError, TypeError) as error:
            scalar.value = old_value
            self.lpywidget.statusBar().showMessage(str(error), 6000)
            return
        scalar.value = value
        if not self.lpywidget.scalarEditor.sameValue(old_value, value):
            self.parameterEdits[scalar.name] = value
            self.setEdited(True)
            self.lpywidget.projectParameterEdited()

    def editRuntimeObject(self, name, value):
        if self.readonly or self.lpywidget.isRunning() or self.parameterGeneration != self.documentGeneration:
            return
        editor = self.lpywidget.runtimeObjectEditor
        category, kind, _ = editor.parameters[name]
        try:
            if self.parameterState(self.parameterRecovery or self.fname) != self.parameterFileState:
                raise ValueError("The parameter companion changed on disk. Run the model to refresh the controls.")
            self.lsystem.setRuntimeParameter(name, value)
            current = self.lsystem.runtimeParameter(name)
            set_graphic_parameter(self.runtimeParameters, category, name, kind, current)
        except (OSError, RuntimeError, ValueError, TypeError) as error:
            self.lpywidget.statusBar().showMessage(str(error), 6000)
            return
        self.parameterEdits[name] = current
        editor.setParameters(graphic_parameters(self.runtimeParameters))
        self.setEdited(True)
        self.lpywidget.projectParameterEdited(True)

    def prepareExecution(self, artifact, same_artifact, resume):
        configured, state = self.configuredParameters(self.fname)
        same_parameters = state == self.parameterFileState
        # A changed companion starts a new execution so load-time expressions
        # and the starting tree see its overrides together.
        resume = resume and same_parameters
        try:
            if resume:
                model = self.lsystem
            else:
                overrides = self.lsystem.runtimeParameterValues() if same_artifact and same_parameters else {}
                overrides.update(parameter_overrides(configured))
                overrides.update(self.parameterEdits)
                model = artifact.load(overrides)
            parameters = parameters_from_runtime(model.runtimeParameters(), configured)
        except (RuntimeError, ValueError, OverflowError, TypeError) as error:
            if configured is None:
                raise
            raise ValueError(f"{state[0]}: {error}") from error
        return model, not resume, {"parameters": (parameters, configured, state)}

    def resumesExecution(self, action):
        if self.tree is None or self.nbiterations >= self.lsystem.derivationLength:
            return False
        return action == 'step' or (action in ('animate', 'record') and self.nbiterations > 0)

    def executeAction(self, action, compiled_model, fresh, on_done, *,
                      recording=None, recording_suffix="png", parameters=None):
        execution = _CppExecution(compiled_model, on_done, parameters=parameters)
        self._execution = execution
        continued = not fresh and self.lsystem is compiled_model and self.tree is not None
        try:
            if action in ('animate', 'record'):
                self._scheduleFrames(execution, continued, recording, recording_suffix)
                return

            model = compiled_model
            begin = monotonic()
            derived = False
            if action == 'run':
                tree = model.derive()
                iteration = model.context().getIterationNb()
                derived = True
            elif action == 'step' and continued and self.nbiterations < model.derivationLength:
                tree = model.derive(self.tree, self.nbiterations, 1)
                iteration = self.nbiterations + 1
                derived = True
            elif action in ('step', 'rewind'):
                tree, iteration = model.axiom, 0
            else:
                raise ValueError(f"Unknown C++ simulation action {action!r}")

            evaluated = monotonic()
            scene = model.getLastComputedScene() if derived else None
            if scene is None:
                scene = model.sceneInterpretation(tree)
            fit = self.firstView or (action == 'run' and self.lpywidget.fitRunView)
            mode = eStatic if fit else eAnimatedPrimitives
            self._publishFrame(execution, tree, iteration, scene, evaluated - begin,
                               mode, start_viewer=True, plot_start=evaluated)
        except BaseException:
            self._finishExecution(execution, notify=False)
            raise
        self._finishExecution(execution)

    def _scheduleFrames(self, execution, continued, recording, suffix):
        model = execution.model
        length = model.derivationLength
        if continued and 0 < self.nbiterations < length:
            tree, iteration = self.tree, self.nbiterations
        else:
            tree, iteration = model.axiom, 0
        if recording is not None:
            recording = os.path.abspath(recording)
        digits = len(str(length))
        initial = True
        fit = self.firstView and self.lpywidget.fitAnimationView
        started = monotonic()
        timer = execution.timer = QTimer(self.lpywidget)
        timer.setSingleShot(True)

        def next_frame():
            nonlocal tree, iteration, initial, fit
            if self._execution is not execution or not self.isCurrent():
                self._finishExecution(execution)
                return
            try:
                if initial:
                    tree, scene, stopped = model._prepareAnimationFrame(tree)
                else:
                    tree, scene, stopped = model._prepareAnimationFrame(tree, iteration)
                    iteration += 1

                mode = None
                if initial:
                    mode = eStatic if fit else eAnimatedPrimitives
                elif fit and scene is not None:
                    # The first displayed scene fitted the camera.
                    mode = eAnimatedPrimitives
                    fit = False
                if not self._publishFrame(execution, tree, iteration, scene,
                                          monotonic() - started, mode, start_viewer=initial):
                    self._finishExecution(execution)
                    return
                if recording is not None:
                    self.lpywidget.plotter.save(f"{recording}{iteration:0{digits}d}.{suffix}", suffix)
            except Exception:
                if self._execution is execution:
                    try:
                        self.lpywidget.graberror()
                    finally:
                        self._finishExecution(execution)
                return

            if self._execution is not execution:
                return
            if iteration >= length or stopped:
                self._finishExecution(execution)
                return
            initial = False
            timer.start(int(self.timestep) if recording is None and scene is not None else 0)

        timer.timeout.connect(next_frame)
        timer.start(0)

    def _publishFrame(self, execution, tree, iteration, scene, timing,
                      mode, *, start_viewer, plot_start=None):
        if self._execution is not execution or not self.isCurrent():
            return False
        widget = self.lpywidget
        if scene is not None:
            if start_viewer:
                widget.viewer.start()
            if mode is not None:
                widget.viewer.setAnimation(mode)
            if self._execution is not execution or not self.isCurrent():
                return False
            widget.viewer_plot(scene)
            if self._execution is not execution or not self.isCurrent():
                return False
            self.firstView = False
        self.lsystem = execution.model
        if execution.parameters is not None:
            self.runtimeParameters, self.configuredRuntimeParameters, self.parameterFileState = execution.parameters
            self.parameterGeneration = self.documentGeneration
            execution.parameters = None
            self.showRuntimeParameters()
        self.setTree(tree, iteration, timing,
                     None if plot_start is None else monotonic() - plot_start)
        return self._execution is execution

    def _finishExecution(self, execution, *, notify=True):
        if self._execution is execution:
            self._execution = None
            if execution.timer is not None:
                execution.timer.stop()
                execution.timer.deleteLater()
            if notify:
                execution.on_done()

    def cancelExecution(self):
        if self._execution is not None:
            self._finishExecution(self._execution)

    def errorDiagnostic(self, error):
        # #line preserves the model line. Columns refer to generated C++.
        labels = (self.fname,) if self.fname else ('<string>', 'model.lcpp')
        first_error = None
        for line in str(error).splitlines():
            line = line.strip()
            for label in labels:
                location = re.match(
                    rf"{re.escape(label)}(?::(?: line )?(\d+)(?::\d+)?:|\((\d+)(?:,\d+)?\)\s*:)\s*(.*)",
                    line,
                )
                if location and not re.match(r"(?:warning|note|remark)\b", location[3], re.I):
                    return int(location[1] or location[2]), location[3]
            if first_error is None and re.search(r":\s*(?:fatal )?error\b", line, re.I):
                first_error = line
        return None, first_error or str(error)


def _named_backup_path(filename):
    return os.path.join(os.path.dirname(filename), '#' + os.path.basename(filename) + '#')


def remove_recovery_files(filename):
    os.remove(filename)
    sidecar_path(filename).unlink(missing_ok=True)


def _read_source(path, filename):
    with open(path, 'rb') as stream:
        raw = stream.read()
    backend, initialize = STUDIO_BACKENDS.resolve_for_editor(raw, filename)
    encoding = 'utf-8-sig' if raw.startswith(BOM_UTF8) else backend.encoding
    with TextIOWrapper(BytesIO(raw), encoding=encoding) as stream:
        return backend, stream.read(), initialize


def _read_document_source(widget, filename):
    backup = _named_backup_path(filename)
    recovered = False
    if os.path.exists(backup):
        answer = QMessageBox.warning(
            widget, "Recovery mode",
            "A backup file '" + os.path.basename(backup) + "' exists. Do you want to recover ?",
            QMessageBox.Ok, QMessageBox.Discard,
        )
        recovered = answer == QMessageBox.Ok
        if answer == QMessageBox.Discard:
            remove_recovery_files(backup)
    backend, source, initialize = _read_source(backup if recovered else filename, filename)
    return backend, source, recovered, initialize


PYTHON_BACKEND = StudioBackend(
    language="python",
    template=defaultcode,
    simulation_type=LpySimulation,
    capabilities=frozenset({
        StudioCapability.RUN,
        StudioCapability.STEP,
        StudioCapability.ITERATE,
        StudioCapability.STEP_INTERPRETATION,
        StudioCapability.ANIMATE,
        StudioCapability.REWIND,
        StudioCapability.RECORD,
        StudioCapability.DEBUG,
        StudioCapability.PROFILE,
        StudioCapability.EXECUTE_IN_SHELL,
        StudioCapability.CANCEL,
    }),
)
CPP_BACKEND = StudioBackend(
    language="cpp",
    template="%language: cpp\n" + defaultcode.replace("Axiom: ", "Axiom: F(1)"),
    simulation_type=CppSimulation,
    capabilities=frozenset({
        StudioCapability.RUN,
        StudioCapability.STEP,
        StudioCapability.REWIND,
        StudioCapability.ANIMATE,
        StudioCapability.RECORD,
        StudioCapability.CANCEL,
        StudioCapability.RUNTIME_PARAMETERS,
    }),
    label="C++",
    extension=".lcpp",
    editor_mode="cpp",
    encoding="utf-8",
    compilation_factory=CppCompilation,
)
STUDIO_BACKENDS = StudioBackendRegistry(PYTHON_BACKEND)
STUDIO_BACKENDS.register(CPP_BACKEND)


def create_simulation(widget, index, filename=None, *, backend=None, recovery_file=None):
    if filename is None and recovery_file is None:
        backend = backend or STUDIO_BACKENDS.default
        return backend.simulation_type(widget, index, backend=backend)

    if recovery_file is None:
        filename = os.path.abspath(filename)
        backend, source, recovered, initialize = _read_document_source(widget, filename)
    else:
        backend, source, initialize = _read_source(recovery_file, recovery_file)

    simulation = backend.simulation_type(widget, index, backend=backend)
    if recovery_file is None:
        simulation.loadFileSource(filename, source, recovered, initialize)
    else:
        simulation.loadRecoveredSource(recovery_file, source, initialize)
    return simulation
