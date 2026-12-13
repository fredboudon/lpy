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
  utilise le SDK 14.5 indiqué ci-dessous.
- Scénario de référence Qt hors écran sur une archive du commit initial.
  Ouverture, dérivation, remontée à l'axiome, pas à pas, itération, animation,
  profilage, débogage, sauvegarde et réouverture réussis. Une visionneuse
  instrumentée a reçu de vraies scènes PlantGL. L'interprétation pas à pas
  provoquait déjà un crash dans `PglTurtleDrawer::partialView` hors écran.

## Reprise

Consulter la [feuille de route Studio](MULTILANGUAGE_GUI_ROADMAP.md) et ouvrir
une session de travail pour le lot explicitement demandé. Les exemples natifs
se trouvent sous [share/examples/lcpp](share/examples/lcpp).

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
