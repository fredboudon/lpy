# Performances de LPy avant et après la refactorisation

Mesures du 7 décembre 2026 sur un Apple M4 Pro, macOS 27.0.1 et Python 3.12.11. Les révisions `7246140` et `965a160` ont été compilées séparément avec Apple Clang 21, les mêmes dépendances et les mêmes options Release `-O2 -DNDEBUG`. Les fichiers `.lpy` d’origine sont identiques entre les deux révisions. Les modèles et le banc de mesure sont dans ce répertoire.

## Backend Python

| Corpus comparable | Nombre | Chargement actuel / ancien | Dérivation actuelle / ancienne |
| --- | ---: | ---: | ---: |
| Exemples | 14 | 0,96× | 1,14× |
| Tests du dépôt | 19 | 0,99× | 0,73× |
| Tests et charges adaptées | 21 | 0,99× | 0,74× |
| Ensemble avec charges adaptées | 35 | 0,98× | 0,88× |

Les ratios sont des moyennes géométriques par modèle. Parmi les 35 paires, 32 ont les mêmes modules et arguments en sortie de dérivation. Pour `dynamicprofile`, `ex_pglsymbol` et `sweepwithpyfunction`, la structure a été vérifiée et certains objets Python n’ont pas pu être comparés par valeur.

| Modèle | Ancien, ms | Actuel, ms | Écart de dérivation |
| --- | ---: | ---: | ---: |
| `apicaldominancy` | 66,42 | 80,44 | +21 % |
| `ex_lsystem1` | 80,19 | 92,37 | +15 % |
| `ex_lsystem4` | 49,33 | 58,58 | +19 % |
| `ex_lsystem5` | 0,213 | 0,336 | +58 % |
| `ex_lsystem5b` | 4,05 | 6,36 | +57 % |
| `test_kwd` | 0,279 | 0,138 | −51 % |
| `test_perf` adapté | 350,29 | 168,66 | −52 % |

Une seconde mesure a reproduit les ralentissements de `apicaldominancy`, `ex_lsystem5` et `ex_lsystem5b`. La comparaison porte sur les deux révisions complètes.

Sur les 14 paires où l’interprétation transforme l’arbre et où les arguments en sortie concordent, le ratio géométrique des temps d’interprétation est de 0,97×.

Quatre fichiers d’origine sont hors agrégat. `diese_bug` déclenche une erreur de syntaxe des deux côtés et `test_matching_future` une assertion à la dérivation des deux côtés. `test_perf` importe `time.clock`, retiré de Python, d’où une copie locale qui conserve les règles et désactive cette instrumentation. `test/extension/alias.lpy` charge dans la version actuelle et échoue au parsing dans la révision ancienne.

## Ports C++

Six ports ont les mêmes modules et arguments après dérivation et interprétation, à la précision mesurée. Dans `ex_lsystem5`, la variante portée utilise 40 modules initiaux au lieu de 100. Les additions du modèle complet dépassent la plage des entiers natifs 64 bits. Le port d’`ex_lsystem2` est conservé comme cas de diagnostic. Sa sortie compte 1 368 modules contre 861 en Python sur une grammaire qui utilise `?P`. Ses temps sont hors comparaison entre backends.

| Modèle | Dérivation LPy actuel, ms | Dérivation LCpp actuel, ms | Dérivation LCpp avec code généré en `-O2`, ms |
| --- | ---: | ---: | ---: |
| `ex_lsystem3` | 0,128 | 0,261 | |
| `ex_lsystem5`, 40 modules initiaux | 0,131 | 0,391 | 0,114 |
| Koch, 7 itérations, 32 769 modules | 7,32 | 23,58 | 6,75 |
| `test_perf` adapté, 100 itérations, 21 000 modules | 168,66 | 2 411,23 | 948,11 |

Les ports d’alias et d’interprétation récursive sont aussi vérifiés. Leurs mesures sont dans le CSV. Le cas d’interprétation récursive comporte un rappel de test Python qui construit une scène. La durée de dérivation y couvre un travail différent dans les deux backends.

Sur `ex_lsystem5` à 40 modules, l’interprétation prend 0,173 ms en Python, 0,178 ms en C++ par défaut et 0,054 ms avec le code généré en `-O2`. Le chargement d’un `.lcpp` par défaut, compilation incluse, prend environ 0,64 à 0,72 s sur ces modèles. Dans l’essai séparé avec `-O2`, il prend 0,79 à 0,84 s. LPy ne transmet actuellement aucun niveau d’optimisation au compilateur du modèle par défaut.

## Protocole et reproduction

Chaque couple modèle/version tourne dans un processus Python isolé. Le chargement, la dérivation et l’interprétation sont chronométrés séparément. Les valeurs sont des médianes de sept lots après échauffement, avec trois chargements mesurés pour les modèles natifs. La dérivation et l’interprétation réutilisent le modèle chargé. L’interprétation mesure la production de l’arbre interprété. Le protocole ne chronomètre pas l’affichage OpenGL. Certains rappels des modèles construisent néanmoins une scène pendant la dérivation.

La graine aléatoire est fixée pour les contrôles de sortie et avant chaque lot. Les contrôles comparent le nom et l’arité des modules, puis les valeurs des arguments sérialisables en distinguant les types scalaires. Les flottants sont comparés à 12 chiffres significatifs. Le CSV contient aussi les valeurs individuelles des lots et les erreurs rencontrées.

Depuis la racine du dépôt, avec l’environnement de développement LPy actif et `SDKROOT` configuré sur macOS, préparer deux builds et deux packages de test séparés.

```sh
bench_dir=$(mktemp -d)
mkdir "$bench_dir/baseline"
git archive 7246140 | tar -xf - -C "$bench_dir/baseline"

for edition in baseline current; do
    source_dir="$PWD"
    if test "$edition" = baseline; then source_dir="$bench_dir/baseline"; fi
    build_dir="$bench_dir/build-$edition"
    cmake -S "$source_dir" -B "$build_dir" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$CONDA_PREFIX" \
        -DPython3_EXECUTABLE="$CONDA_PREFIX/bin/python" -DBUILD_TESTING=OFF
    cmake --build "$build_dir" -j 5
    mkdir -p "$bench_dir/python-$edition/openalea"
    cp -R "$source_dir/src/openalea/lpy" "$bench_dir/python-$edition/openalea/"
    ln -sf "$build_dir/src/wrapper/__lpy_kernel__.so" \
        "$bench_dir/python-$edition/openalea/lpy/__lpy_kernel__.so"
done

python benchmarks/backend-performance/run.py \
    --envdir "$bench_dir" --output "$bench_dir/results.json" --timeout 40

python benchmarks/backend-performance/run.py \
    --envdir "$bench_dir" --output "$bench_dir/koch7.json" \
    --model share/examples/ex_vonkoch.lpy --iterations 7
```

Pour l’essai avec optimisation du code généré, faire pointer `CXX` vers un script exécutable qui appelle `/usr/bin/c++ -O2 "$@"`, puis relancer les mêmes cas.

Les mesures par modèle sont dans [resultats.csv](resultats.csv).

## Stockage des champs typés en C++

Comparaison avec `34f0a94` sur macOS arm64, avec le noyau en Release (`-O3`) et les modèles C++ générés compilés avec `-O2`. Chaque temps est la médiane de dix dérivations de 100 itérations, en millisecondes. Deux processus par version effectuent chacun une dérivation de chauffe puis cinq dérivations chronométrées. L’ordre des versions est inversé au second passage. Le chargement, la compilation et l’interprétation sont hors chronométrage.

| Modèle | Avant (ms) | Champs typés (ms) | Évolution du temps |
|---|---:|---:|---:|
| Python, règle statique | 166,7 | 159,0 | -4,6 % |
| Python, capture réutilisée | 1718,7 | 1768,0 | +2,9 % |
| C++, règle statique | 82,8 | 76,7 | -7,4 % |
| C++, corps dynamique | 433,5 | 380,9 | -12,1 % |
| C++, objet utilisateur `Position` | 53,5 | 45,9 | -14,2 % |

Les quatre variantes de `test_perf` produisent 21 000 modules. Dans la variante Python avec capture, la règle `C(x) --> C(0)` est remplacée par `C(x): produce C(x)`. Le [modèle à trois champs](models/test_perf-position.lcpp) fait circuler `A(double length, Position pos, double diameter)` pendant la dérivation et se termine avec 1 000 modules `Result(98.0, 1.0)`. Pour chaque modèle, les empreintes des noms, arités et valeurs après dérivation et après interprétation concordent entre les deux versions.
