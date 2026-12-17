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

## Session 2 — Documents C++ dans Studio

- Studio enregistre l'adaptateur `cpp` et crée les documents par **File → New
  C++ model**. Les filtres d'ouverture et d'enregistrement utilisent les
  extensions des adaptateurs. La lecture résout d'abord le langage sur les
  octets via le cœur, puis applique l'encodage du backend. Le C++ utilise
  UTF-8. Les séparateurs de paragraphes de Qt sont enregistrés en LF.
- **Run** compile et dérive le tampon courant, y compris les modifications
  non enregistrées. La simulation C++ reste synchrone même si l'option
  d'exécution en arrière-plan de Studio est activée. La scène de dérivation déjà
  calculée est utilisée si elle existe. Dans les autres cas, Studio appelle
  `sceneInterpretation` et affiche la scène PlantGL. Le chemin du modèle
  est transmis à `setCode` et aux directives C++ `#line`.
- Un header valide prime sur le suffixe à l'ouverture, à la récupération
  et au rechargement externe. Après une édition, Studio applique un changement
  de backend à la prochaine exécution ou sauvegarde. Il conserve le document
  Qt, le curseur et l'historique d'annulation. L'adaptateur précédent reste
  en mémoire jusqu'à une sauvegarde ou un rechargement réussi afin de restaurer
  ses paramètres si l'utilisateur annule le changement de langage.
- Les tests et la revue couvrent aussi le réordonnancement des onglets,
  le rechargement à l'activation après fermeture, les sauvegardes annulées,
  la confirmation d'écrasement après ajout du suffixe, le respect de la
  lecture seule et les diagnostics sans modification de l'historique d'édition.
- Agents. Sol 6.2 en Medium pour l'éditeur Qt et ses tests. Sol 6.2 en High
  pour le contrat natif et la conservation des chemins de diagnostic. Astra
  6.3 en High pour la revue indépendante et les reproductions Qt. L'agent
  principal a intégré le registre, le cycle des documents et la simulation.

### Vérifications après modification

- Builds Release reconstruits avec et sans bindings. CTest ON 11/11
  sur Python 3.12 et 3.14. CTest OFF 9/9. Les tests natifs ciblés sur les
  diagnostics et le rechargement passent 7/7 avec chacun des deux Python.
- Suite pytest complète hors `test/test_ui.py`, 739 réussites avec
  `plantgl-devel` et Python 3.12. Les 56 tests ciblés de Studio, de l'éditeur et
  du résolveur passent sur cet environnement. Avec `lpy14`, ces mêmes tests
  et le modèle de paramètres tabulaires passent en Python 3.14 (57 réussites).
  Le passage complet dans le préfixe CI 3.14 séparé a été interrompu au
  démarrage de la fenêtre hors écran, lors du chargement de l'icône Qt avant
  l'initialisation des adaptateurs. Ce passage ne fournit pas de résultat global.
- Studio hors écran ouvre `branching.lcpp` avec un onglet Python. Il
  produit 63 formes en cinq dérivations, puis 15 formes en trois dérivations
  après édition, sauvegarde UTF-8 et réouverture. Le programme autonome
  `branching.py --no-viewer` garde son résultat de référence.
- Le rendu est contrôlé par interception des scènes PlantGL sous Qt hors
  écran. La visionneuse OpenGL interactive reste hors de ce test. Le
  compilateur natif lance toujours la compilation dans un répertoire
  temporaire et ne cherche pas automatiquement les en-têtes entre guillemets
  dans le répertoire du modèle.

Commits locaux de la session. `4066695` conserve le chemin dans les diagnostics
du compilateur natif. `882a744` intègre la création, l'éditeur, l'exécution
et leurs tests dans Studio.

## Session 3 — Interaction et compilation

- Les capacités C++ couvrent Run, Step, Rewind, Animate, Record et Stop.
  La dérivation, les hooks natifs, l'interprétation et la publication des
  scènes restent sur le thread Qt. Un QTimer cadence les images d'animation ;
  les hooks peuvent masquer une image ou interrompre la dérivation.
  Le débogage, le profilage et les paramètres C++ restent hors périmètre.
- `CppCompilation` sépare l'analyse, la génération et le compilateur natif
  (worker sans GIL) du chargement des bibliothèques et de la construction
  du moteur (thread propriétaire). Le worker dispose d'une copie des noms
  de modules : il ne manipule ni les classes globales, ni PlantGL, ni Qt GUI.
  Les arbres et valeurs typées gardent vivante la bibliothèque dont ils
  dépendent. Chaque chargement du résultat compilé utilise une copie distincte
  de la bibliothèque, afin de réinitialiser ses globals C++ lors d'un Run.
- Studio associe chaque requête à la simulation, au texte, au chemin et à
  la génération du document. L'édition, le changement de chemin, la fermeture
  et Stop invalident la requête ; les résultats et diagnostics périmés ne
  sont pas publiés. Les builds d'onglets en arrière-plan sont revalidés avant
  exécution. Le dernier arbre et la dernière scène affichés sont conservés
  en cas d'échec. Les diagnostics conservent les lignes du texte source.
- Correctif final du cache : abandon de la dépendance au manifeste d'en-têtes
  et aux horodatages. La clé inclut la résolution des modules, la source, le
  chemin, l'environnement, le driver et le SHA-256 du texte prétraité. La
  bibliothèque est compilée à partir de ce même instantané ; un changement
  d'en-tête entre les deux étapes ne peut donc pas produire un résultat
  incohérent avec l'empreinte. Une nouvelle vérification du prétraitement
  détecte les en-têtes transitifs, les nouveaux en-têtes prioritaires et
  `__has_include`. Un driver remplacé pendant le build rend le résultat
  non réutilisable. Le cache reste en mémoire, par document. Une reprise
  d'exécution non revalidable conserve la bibliothèque de l'arbre en cours.
  Le contrat et les limites sont décrits dans
  [backend-execution-contract.md](doc/backend-execution-contract.md).

### Vérifications après modification

- Les résultats retrouvés avant le dernier correctif étaient 762 réussites
  en Python 3.12 et 748 réussites, 14 ignorés en Python 3.14
  (dépendance `lark` absente). Ils ne constituaient pas une validation
  du correctif inachevé.
- Après finalisation, reconstruction CMake Release des trois configurations :
  Python 3.12 et Python 3.14 avec bindings, CTest 11/11 chacun ;
  `LPY_BUILD_PYTHON=OFF`, CTest 9/9.
- Les huit tests ciblés de compilation/cache passent dans chacun des deux
  environnements. Les régressions supplémentaires couvrent les modifications
  d'en-têtes pendant la compilation, le remplacement du driver pendant le
  build et la revalidation d'un build terminé dans un onglet en arrière-plan.
- Suites pytest complètes, hors `test/test_ui.py` (comme en CI), sur les
  kernels reconstruits : 764 réussites, 0 échec, 0 ignoré, 269 warnings
  en Python 3.12 (150,63 s) ; mêmes résultats en Python 3.14 (148,73 s).
  En 3.14, `lark` et les dépendances pytest ont été chargés depuis le cache
  Conda, sans installation dans le préfixe. Le test supplémentaire de
  revalidation en arrière-plan, ajouté après le lancement de ces suites,
  passe séparément sur les deux versions : 765 tests distincts validés
  par version. Le passage ciblé émet un avertissement Qt à la destruction
  d'un timer, sans échec ; aucun avertissement de ce type n'est apparu
  dans les journaux des deux suites complètes.
- L'intégration Studio est vérifiée avec Qt hors écran et interception des
  scènes PlantGL. Le rendu OpenGL interactif n'est pas revalidé à cette reprise.
  L'annulation tue le groupe de processus du compilateur sur Unix ; sur Windows
  elle invalide la requête, mais laisse le compilateur et ses descendants
  terminer. Les outils MSVC/clang-cl ne sont pas vérifiés sur cet hôte.
  Les appels natifs en cours restent synchrones, l'annulation s'opère à leur
  frontière. La détection des modifications du compilateur ne couvre pas
  les changements d'outils secondaires ou de bibliothèques externes lorsque
  le driver et le texte prétraité ne changent pas.

### Commits locaux

La session est reprise sur `multilanguage-gui`, au commit `6ea9f75`.
Les modifications de la session sont conservées dans l'arbre de travail.
À la reprise, `git add` est bloqué par l'accès en lecture seule à `.git`
(`index.lock: Operation not permitted`). Les commits restent à effectuer
dans un environnement autorisé ; aucun push n'a été tenté.
Les fichiers indépendants `MULTIRUNTIME_ROADMAP.md` et
`share/tutorial/03 - subdivision-curves/lane-riesenfeld.lpy` restent hors
du périmètre des commits.

## Reprise — Session 4

Après enregistrement des commits de la session 3, définir le contrat natif
des paramètres à chaud (types, lecture, écriture, validation et ownership).
Le moteur doit pouvoir appliquer une valeur scalaire à la frontière sûre
d'une dérivation sans recompiler et sans callback Python par production.
Conserver les invariants de publication sur le thread Qt, de durée de vie
des objets natifs et de réinitialisation du modèle. Consulter la
[feuille de route Studio](MULTILANGUAGE_GUI_ROADMAP.md) et les
[exemples natifs](share/examples/lcpp).

### Environnement de validation

Les builds de la session 3 se trouvent dans `/private/tmp/lpy-s3-312`,
`/private/tmp/lpy-s3-314` et `/private/tmp/lpy-s3-OFF`. Pour reproduire la
validation avec bindings sur cet hôte, choisir la variante 312 ou 314 :

```sh
variant=314
envname=lpy14  # plantgl-devel pour 312
export CONDA_PREFIX="$HOME/Develop/miniforge3/envs/$envname"
export PATH="$CONDA_PREFIX/bin:$HOME/Develop/miniforge3/envs/plantgl-devel/bin:$PATH"
export SDKROOT="$HOME/Develop/SDK/MacOSX14.5.sdk"
export CXX=/usr/bin/c++
export QT_QPA_PLATFORM=offscreen
build_dir="/private/tmp/lpy-s3-$variant"
cmake --build "$build_dir" --parallel 4
ctest -j4 --test-dir "$build_dir" --output-on-failure --no-tests=error
export LPY_TEST_BUILD_DIR="$build_dir"
```

Tester directement le kernel reconstruit dans un paquet temporaire, sans
réinstaller LPy dans Conda. Les chemins de cache ci-dessous correspondent aux
dépendances Python pures disponibles localement lors de la session 3.

```sh
python - <<'PY'
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

sys.path.insert(0, str(Path("test").resolve()))
from cembedding.test_cembedding import stage_python_package

build = Path(os.environ["LPY_TEST_BUILD_DIR"])
with TemporaryDirectory() as tmp:
    staging = Path(tmp)
    env = stage_python_package(build / "src/wrapper/__lpy_kernel__.so",
                               staging, build / "src/cpp")
    env.update(XDG_CONFIG_HOME=str(staging / "config"),
               MPLCONFIGDIR=str(staging / "mpl"))
    if sys.version_info[:2] == (3, 14):
        packages = ("pytest-8.4.2-pyhd8ed1ab_0", "iniconfig-2.0.0-pyhd8ed1ab_1",
                    "pluggy-1.6.0-pyhd8ed1ab_0", "lark-1.2.2-pyhd8ed1ab_1")
        cache = Path(sys.prefix).parents[1] / "pkgs"
        env["PYTHONPATH"] += os.pathsep + os.pathsep.join(
            str(cache / package / "site-packages") for package in packages)
    subprocess.run([sys.executable, "-m", "pytest", "-q", "test",
                    "--ignore=test/test_ui.py"], env=env, check=True)
PY
```
