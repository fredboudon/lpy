from openalea.plantgl.gui.qt.QtCore import QDir
import os

def getTmpLpyDir():
    tmpdir = os.path.join(str(QDir.tempPath()),'lpy','new')
    if not os.path.exists(tmpdir):
        os.makedirs(tmpdir)
    return tmpdir

tmpfileid = None
prefix = 'lpytmp_'


def getNewTmpLpyFile(extension='.lpy'):
    global tmpfileid
    directory = getTmpLpyDir()
    if tmpfileid is None:
        ids = [int(os.path.splitext(os.path.basename(filename))[0][len(prefix):])
               for filename in getPreviousTmpLpyFiles()]
        tmpfileid = max(ids, default=-1)
    tmpfileid += 1
    return os.path.abspath(os.path.join(directory, f'{prefix}{tmpfileid}{extension}'))


def getPreviousTmpLpyFiles():
    directory = getTmpLpyDir()
    files = []
    for filename in os.listdir(directory):
        stem, extension = os.path.splitext(filename)
        if extension and stem.startswith(prefix) and stem[len(prefix):].isdecimal():
            files.append(os.path.abspath(os.path.join(directory, filename)))
    return files
