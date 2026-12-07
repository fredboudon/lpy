"""Derive a C++ L-system and display its PlantGL scene."""

import argparse
from pathlib import Path

from openalea.lpy import LsystemCpp


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--no-viewer", action="store_true", help="Build the scene without opening a window.")
    args = parser.parse_args()

    system = LsystemCpp(Path(__file__).with_suffix(".lcpp"))
    derived = system.derive()

    # Apply the interpretation rules and run the PlantGL turtle.
    scene = system.sceneInterpretation(derived)
    print(f"{system.derivationLength} derivation steps, {len(scene)} PlantGL shapes")
    if args.no_viewer:
        return 0

    from openalea.plantgl.all import Viewer
    from openalea.plantgl.gui.qt.QtWidgets import QApplication

    app = QApplication.instance() or QApplication([])
    Viewer.display(scene)
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
