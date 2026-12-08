# Comparaison directe des backends Python et C++

Les [mesures après profilage de test_perf](PROFILAGE.md) reprennent ce comparatif après optimisation.

Les mesures portent sur la révision `965a160` compilée en Release sur Apple M4 Pro, avec Python 3.12.11 et Apple Clang 21. Les deux backends sont appelés depuis Python par leurs bindings publics. LPy utilise le moteur de dérivation C++ partagé dans les deux cas. La variante `C++ -O2` ajoute cette option à la compilation du code généré par le modèle, via la variable `CXX`.

## Dérivation

Médianes en millisecondes après chargement du modèle.

| Charge | Modules en sortie | Python | C++ par défaut | C++ `-O2` |
| --- | ---: | ---: | ---: | ---: |
| Ramification, 8 itérations | 2 551 | 0,369 | 1,341 | 0,412 |
| Koch, 7 itérations | 32 769 | 7,60 | 23,55 | 6,44 |
| Contexte gauche `<<`, 40 modules initiaux | 40 | 0,130 | 0,393 | 0,129 |
| `test_perf` adapté, 100 itérations | 21 000 | 166 | 2 353 | 922 |

Par défaut, la dérivation C++ est ici entre 3,0 et 14,2 fois plus lente. Avec le code généré en `-O2`, les trois premiers cas sont proches de Python ou légèrement plus rapides, et `test_perf` reste 5,6 fois plus lent.

## Interprétation et scène PlantGL

| Phase | Python | C++ par défaut | C++ `-O2` |
| --- | ---: | ---: | ---: |
| Chaîne interprétée, ramification | 1,328 ms | 0,846 ms | 0,354 ms |
| Chaîne interprétée, contexte `<<` | 0,167 ms | 0,178 ms | 0,052 ms |
| Scène PlantGL, ramification | 1,279 ms | 1,311 ms | 0,835 ms |

La construction de la scène part de l’arbre dérivé et inclut les règles d’interprétation et l’exécution des commandes de la tortue. Les trois variantes produisent 511 formes dans le même ordre, avec les mêmes boîtes englobantes par forme. L’affichage OpenGL est hors mesure. Les quatre charges produisent les mêmes modules et arguments, avec contrôle des flottants à 12 chiffres significatifs, en dérivation et en interprétation.

## Chargement

Les quatre modèles se chargent en **0,38 à 0,55 ms** avec Python, **0,66 à 0,69 s** avec C++ par défaut et **0,81 à 0,84 s** en compilant le code généré avec `-O2`. Chaque chargement C++ recompilait le modèle. Les mesures de dérivation, d’interprétation et de scène réutilisent ensuite le modèle chargé.

## Reproduction

Le [rapport initial](README.md) décrit la préparation du build Release et du package de test. Utiliser ensuite `--current-only` pour comparer les deux backends actuels. Pour la variante optimisée, faire pointer `CXX` vers un script exécutable qui appelle `/usr/bin/c++ -O2 "$@"` et remplacer `--current-only` par `--cpp-only`.

```sh
runner=benchmarks/backend-performance/run.py
models=benchmarks/backend-performance/models

python "$runner" --current-only --envdir "$bench_dir" --output "$bench_dir/branching.json" \
    --model "$models/branching.lpy" --iterations 8 --scene
python "$runner" --current-only --envdir "$bench_dir" --output "$bench_dir/koch.json" \
    --model share/examples/ex_vonkoch.lpy --iterations 7
python "$runner" --current-only --envdir "$bench_dir" --output "$bench_dir/grammar.json" --timeout 90 \
    --model "$models/ex_lsystem5-40.lpy" --model "$models/test_perf.lpy"
```

Les médianes et les échantillons de chaque lot sont dans [comparatif.csv](comparatif.csv). Le protocole utilise sept lots après échauffement, avec trois chargements mesurés pour les modèles natifs.
