# Suivi multilangage de L-Py Studio

## Session 0 — Référence du 13 décembre 2026

- Branche de travail `multilanguage-gui`, créée depuis `master` au commit
  `5bbd695`. L'arbre de travail initial était propre.
- Le cœur fournit déjà le registre `ModelLoaderRegistry`, la priorité du header
  et un chargement `load_model(path)` qui retourne le type concret. Le scan du
  header peut être partagé avec l'éditeur. La façade de Studio ouvre des
  brouillons et des sauvegardes avant d'appeler le moteur.
- Studio conserve le document Qt, l'état de dérivation et les paramètres par
  simulation. Ses options, le shell, le débogueur, le profilage et les blocs
  `INITIALISATION` dépendent actuellement du contexte Python. Le modèle
  `LsystemParameters` sait déjà construire des paramètres depuis un contexte
  Python et lire ou écrire leur JSON.
- Builds Release macOS arm64 existants. `plantgl-devel` fournit Python 3.12.11,
  PyQt5 et Qt 5.15.15. Le build CMake Python 3.14.10 utilise le préfixe `lpy14`.
  Le préfixe de CI `/private/tmp/lpy-pr-ci-conda-arm64` fournit pytest pour Python
  3.14. Le kernel se teste dans un paquet temporaire via
  `test/cembedding/test_cembedding.py::stage_python_package`, avant les
  installations éditables.
- CTest de référence avec les bindings, 11/11. Build natif de référence dans
  `/private/tmp/lpy-merge.xEF3mH/OFF`, 9/9. Avec le SDK système, le linker des
  modèles natifs de l'environnement 3.14 échoue sur `arm64e.x1`. Ce build
  utilise le SDK 14.5 indiqué ci-dessous. La suite pytest de référence
  compte 689 réussites et 14 tests ignorés avec `test/test_ui.py` exclu,
  conformément au script CI.
- Scénario de référence Qt hors écran sur une archive du commit initial.
  Ouverture, dérivation, remontée à l'axiome, pas à pas, itération, animation,
  profilage, débogage, sauvegarde et réouverture réussis. Une visionneuse
  instrumentée a reçu de vraies scènes PlantGL. L'interprétation pas à pas
  provoquait déjà un crash dans `PglTurtleDrawer::partialView` hors écran.
  `PglTurtle.partialView()` reproduit le crash directement dans PlantGL.

## Session 1 — Adaptateur Python

- `resolve_model_language` expose la résolution du tampon source en réutilisant
  le registre de `load_model`. Les fichiers Python historiques sans suffixe
  reconnu utilisent le backend Python par défaut. Un header valide peut imposer
  Python dans un fichier `.lcpp`. Pour un backend connu du cœur sans adaptateur
  Studio, la sélection signale son indisponibilité avant l'initialisation.
- `StudioBackendRegistry` associe l'identifiant à une fabrique de simulation,
  un modèle de document et des capacités. La fenêtre sélectionne l'adaptateur à
  partir du contenu effectivement ouvert, y compris les sauvegardes. Les
  commandes reflètent les capacités du document courant.
- `LpySimulation` conserve le moteur, le contexte Python, les métadonnées et la
  génération des blocs intégrés. Un brouillon avec header erroné reste éditable
  lorsque son suffixe dispose d'un adaptateur. Le texte brut est sauvegardé sans
  réinjecter l'ancien bloc d'initialisation. Une réouverture valide rétablit le
  chargement normal des paramètres.
- La revue indépendante a vérifié la résolution et les transitions de l'éditeur.
  Les corrections couvrent la récupération, le rechargement refusé, la
  restitution des actions, la libération du verrou Qt en cas d'erreur, le BOM
  UTF-8 et l'état de l'onglet d'index zéro. Le cycle Python conserve le bloc
  historique, le traitement courant des paramètres et le fonctionnement du
  shell. La sélection des suffixes, des headers et des brouillons est testée.
- Agents utilisés. Sol 6.2 en raisonnement Medium pour la référence et les
  vérifications d'environnement. Astra 6.3 en High pour la revue indépendante
  et son contrôle de suivi. L'architecture, le développement et l'intégration
  finale ont été conduits par l'agent principal.

### Vérifications après modification

- CMake Release avec bindings reconstruit en Python 3.12 et 3.14. CTest
  Python 3.14, 11/11. Build natif reconstruit avec `LPY_BUILD_PYTHON=OFF`,
  CTest 9/9. L'exemple `branching.py --no-viewer` produit 63 formes PlantGL
  après cinq dérivations.
- Le scénario Qt de référence reproduit les mêmes compteurs, valeurs et
  livraisons de scènes après adaptation. La visionneuse OpenGL interactive
  reste hors validation de ce scénario, qui utilise Qt hors écran.
- Les tests ciblés de sélection et de Studio passent en Python 3.12
  (36 réussites). Un premier passage complet en Python 3.14 a signalé un
  échec intermittent dans le test Python préexistant de `makestring`
  (`Undefined module with id 107`). Les deux variantes du test ont réussi
  en isolation et les 66 premiers tests ont passé sur le commit de référence.
  La relance complète en Python 3.14 a réussi avec 702 tests passés et
  14 ignorés.
- Le test GUI historique `test/test_ui.py` reste exclu de la commande CI.
  Les nouveaux tests Qt hors écran couvrent des parcours distincts et figurent
  dans `test/test_studio_backend.py`.

## Reprise

Pour la session 2, commencer par enregistrer un adaptateur `cpp` et lui donner
un contrôle d'exécution synchrone avec rendu. Couvrir ensuite la création, le
filtre, les règles d'édition C++ et le chemin des diagnostics. Tester un
`.lcpp` et un `.lpy` dans les mêmes onglets. Décider comment remplacer
l'adaptateur après un changement de langue avec un test de conservation du
texte de l'onglet. La compilation asynchrone et les paramètres C++ ont leurs
propres sessions dans la [feuille de route Studio](MULTILANGUAGE_GUI_ROADMAP.md).
Les exemples natifs se trouvent sous [share/examples/lcpp](share/examples/lcpp).

```sh
lpy_env="$HOME/Develop/miniforge3/envs/lpy14"
build_dir=/private/tmp/lpy-pr-ci-python314
export PATH="$lpy_env/bin:$PATH"
export SDKROOT="$HOME/Develop/SDK/MacOSX14.5.sdk"
export CXX=/usr/bin/c++
export QT_QPA_PLATFORM=offscreen
cmake --build "$build_dir" --parallel 6
ctest -j6 --test-dir "$build_dir" --output-on-failure --no-tests=error
```

Cette commande de test utilise le kernel reconstruit sans réinstaller LPy
dans l'environnement Conda. Sur cet hôte, le préfixe de validation est
`/private/tmp/lpy-pr-ci-conda-arm64` pour Python 3.14. Avec `plantgl-devel`,
utiliser le build `/private/tmp/lpy-merge.xEF3mH/ON` pour Python 3.12.

```sh
export CONDA_PREFIX=/private/tmp/lpy-pr-ci-conda-arm64
export PATH="$CONDA_PREFIX/bin:$PATH"
export LPY_TEST_BUILD_DIR="$build_dir"
python - <<'PY'
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path("test").resolve()))
from cembedding.test_cembedding import stage_python_package

build = Path(os.environ["LPY_TEST_BUILD_DIR"])
with TemporaryDirectory() as staging:
    env = stage_python_package(build / "src/wrapper/__lpy_kernel__.so",
                               Path(staging), build / "src/cpp")
    subprocess.run([sys.executable, "-m", "pytest", "-q", "test",
                    "--ignore=test/test_ui.py"], env=env, check=True)
PY
```
