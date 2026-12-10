# Profilage du port C++ dynamique de test_perf

Le profil CPU initial porte sur le commit `b4caf1a`. Le comparatif ci-dessous mesure l’optimisation seule entre `436eb0e` et `0cfec2d`, à partir de deux builds Release du moteur LPy.

## Profil CPU

L’échantillonnage a duré cinq secondes, à un intervalle de 1 ms, pendant des dérivations répétées. Sur 3 908 échantillons de dérivation C++, 1 421 passent par la fonction de règle générée pour `C(x)` et 918 passent par l’émission des modules. Les piles d’émission montrent l’allocation de l’arbre axial qui recevait chaque résultat temporaire, ainsi que l’allocation du stockage des paramètres. Les nombres sont inclusifs.

Le moteur enregistre désormais une production d’un seul module sans construire d’arbre intermédiaire. Il construit l’arbre à partir du deuxième module émis ou lorsqu’un appel demande un arbre complet. Pour zéro ou un argument, le code C++ généré passe directement un descripteur d’argument à l’émetteur. Le tampon `nproduce` conserve son stockage quand il est déjà vide. La nouvelle vérification couvre le refus d’une règle, les productions d’un ou plusieurs modules, la dérivation arrière et une exception après émission partielle.

## Mesures

Le [comparatif initial](COMPARATIF.md) décrit le build Release et les commandes des quatre charges. Les mesures ont été refaites sur macOS avec Python 3.12, Apple Clang 21 et le SDK macOS 14.5. Les deux builds utilisent les mêmes modèles et le même compilateur. Les colonnes `-O2` activent aussi cette option pour le code généré par les fichiers `.lcpp`. Chaque variante est mesurée dans un processus distinct et les médianes de dérivation excluent le chargement.

| Dérivation, en ms | Python actuel | C++ par défaut | C++ `-O2` avant | C++ `-O2` après |
| --- | ---: | ---: | ---: | ---: |
| Ramification, 8 itérations | 0,352 | 0,772 | 0,382 | 0,329 |
| Koch, 7 itérations | 6,94 | 13,92 | 5,78 | 5,04 |
| Contexte gauche `<<` | 0,111 | 0,328 | 0,099 | 0,094 |
| `test_perf`, ports d’origine | 153 | 1 433 | 593 | 407 |
| `test_perf`, successeur statique dans les deux backends | 153 | 78,2 | 78,0 | 77,1 |

Le port dynamique C++ en `-O2` passe de 593 à 407 ms, soit 31 % de temps en moins. Avec une règle `C(x)` dynamique dans les deux modèles, le C++ prend environ 48 % des 858 ms mesurées en Python. Dans le modèle Python d’origine, LPy précalcule le successeur de `C(x)` et la dérivation prend 153 ms.

Pour comparer deux règles dynamiques, préparer une copie du modèle Python avec la transformation suivante et appeler le banc avec `--worker` dans le même environnement.

```sh
sed 's/^C(x) --> C(0)$/C(x): produce C(0)/' \
    benchmarks/backend-performance/models/test_perf.lpy > "$bench_dir/test_perf-dynamic.lpy"
python benchmarks/backend-performance/run.py \
    --worker "$bench_dir/test_perf-dynamic.lpy" "$bench_dir/python-dynamic.json"
```

Les lignes `python-dynamic` et `cpp-O2-before` du CSV désignent respectivement cette copie et le build de `436eb0e` avec le code généré en `-O2`. Les empreintes des modules et des arguments concordent après dérivation et interprétation pour toutes les variantes de chaque charge. La scène du modèle ramifié conserve aussi les mêmes boîtes englobantes pour ses 511 formes.

Les durées de chargement, de dérivation, d’interprétation et de construction de scène figurent dans les [mesures détaillées](comparatif-dynamique.csv).

## Factorisation de stepProduction et appel depuis Python

Les builds Release de `8d735d4` et `895b266` utilisent Apple Clang et `-O2`, y compris pour les corps de règles générés. Chaque processus charge son modèle, effectue une dérivation de chauffe puis chronomètre cinq dérivations de 100 itérations. Les empreintes des chaînes dérivées et interprétées concordent pour les 21 000 modules.

Sur huit paires alternant l’ordre des versions, les écarts médians par paire sont de +0,13 % en Python statique, +2,58 % en C++ dynamique, −0,80 % en C++ statique et −0,66 % en Python avec capture. Le C++ dynamique ralentit dans les huit paires. Les profils CPU montrent que la boucle de réécriture C++ appelée depuis Python passe de `liblpy` à une instanciation dans `__lpy_kernel__`.

La version appelée `candidate` dans le CSV déplace la définition de `cpp::Lsystem::derive` dans `lsystem.cpp`. Les six permutations des trois versions mesurent respectivement 385,6 ms pour le parent, 388,5 ms pour `895b266` et 369,8 ms après correction en C++ dynamique (médianes des médianes de processus). Le correctif gagne dans les six séries. Sur quatre paires supplémentaires face à `895b266`, les écarts médians sont de −0,49 % en Python statique, −1,04 % en C++ statique et +1,21 % en Python avec capture. [530 mesures individuelles](test-perf-step-production.csv)

## Extraction de la règle abstraite et de l’index commun

Six paires comparent le parent `80c7e5a` (`before`) à l’index commun de ce commit (`after`). L’ordre des versions alterne à chaque paire. Chaque processus vérifie les empreintes des chaînes dérivées et interprétées, puis chronomètre cinq dérivations de 100 itérations après échauffement. Les deux moteurs et les corps C++ générés sont compilés avec `-O2`.

| Modèle | Avant (ms) | Après (ms) | Écart médian par paire |
| --- | ---: | ---: | ---: |
| Python statique | 158,62 | 158,22 | −0,08 % |
| C++ dynamique | 369,25 | 366,56 | +0,14 % |
| C++ statique | 77,41 | 77,29 | −0,19 % |
| Python avec capture | 1 670,25 | 1 706,63 | +0,32 % |

Les durées sont les médianes des six médianes par processus. L’écart est calculé dans chaque paire avant de prendre sa médiane. Pour chaque modèle, chaque version gagne trois paires. [240 mesures individuelles](test-perf-rule-index.csv)

## Stockage polymorphe dans les groupes de règles

Six paires comparent `1b3fcbb` (`before`) au stockage par `unique_ptr<core::LsysRule>` (`after`), en inversant l’ordre des versions à chaque paire. Les builds Release et le code des modèles C++ utilisent `-O2`. Chaque processus chronomètre cinq dérivations de 100 itérations après échauffement. Les empreintes après dérivation et interprétation concordent. Les durées excluent le chargement du modèle et la copie éventuelle de sous-systèmes.

| Modèle | Avant (ms) | Après (ms) | Écart médian par paire |
| --- | ---: | ---: | ---: |
| Python statique | 159,92 | 162,89 | +1,98 % |
| C++ dynamique | 363,08 | 363,21 | −0,66 % |
| C++ statique | 77,31 | 77,10 | +0,05 % |
| Python avec capture | 1 707,14 | 1 695,30 | −0,84 % |

Les durées sont les médianes des médianes par processus. Le modèle Python statique ralentit dans cinq paires sur six. [240 mesures individuelles](test-perf-rule-groups.csv)

## Exécution de productions Python et C++ dans un même Lsystem

Six paires alternent le parent `1f29026` et la version qui accepte des règles de production mixtes. Les quatre modèles utilisent chacun un seul backend pour mesurer le coût sur les dérivations existantes. Chaque processus vérifie les empreintes des chaînes dérivées et interprétées, puis mesure cinq dérivations de 100 itérations après échauffement avec les builds et les corps C++ en `-O2`.

| Modèle | Avant (ms) | Après (ms) | Écart médian par paire |
| --- | ---: | ---: | ---: |
| Python statique | 162,92 | 161,26 | −0,27 % |
| C++ dynamique | 367,62 | 391,64 | +6,61 % |
| C++ statique | 76,80 | 81,80 | +6,85 % |
| Python avec capture | 1 703,35 | 1 728,60 | +1,44 % |

Les durées sont les médianes des médianes par processus. Les deux modèles C++ et le Python avec capture sont plus lents dans chacune des six paires. [240 mesures individuelles](test-perf-mixed-rules.csv)

## Parcours homogène des règles de production

Sur `eb3a966`, un profil CPU de quatre secondes par modèle après échauffement place `RulePtrMap::anyCandidate` en tête de pile dans 276 échantillons en C++ statique et 59 en dynamique. Le choix du parcours homogène ou mixte était répété pour chaque module. Avec ce choix effectué une fois par plage de dérivation, le symbole disparaît des têtes de pile du profil statique et le premier comparatif donne −6,98 % en statique et −1,83 % en dynamique (écarts médians sur six paires).

Le profil dynamique de cette version intermédiaire montre encore `__dynamic_cast` sous l’exécution des règles. Chaque appel cherchait le contexte capable d’accumuler les productions pour `nproduce`. Le contexte actif fournit désormais cet accès par une méthode virtuelle commune aux deux backends.

Six nouvelles paires comparent le correctif complet à `eb3a966`. Les versions alternent en premier dans chaque paire. Chaque processus vérifie les empreintes des chaînes dérivées et interprétées, puis mesure cinq dérivations de 100 itérations après échauffement. Les builds et les corps C++ utilisent `-O2`.

| Modèle | Avant (ms) | Après (ms) | Écart médian par paire | Paires plus rapides |
| --- | ---: | ---: | ---: | ---: |
| C++ statique | 82,01 | 76,20 | −6,99 % | 6/6 |
| C++ dynamique | 388,76 | 355,17 | −8,65 % | 6/6 |

Les temps sont les médianes des médianes de processus. [120 mesures individuelles](test-perf-homogeneous-rules.csv)

## Nettoyage de Lsystem

Six paires comparent le parent `b36bdc9` au nettoyage de `Lsystem`, en inversant l’ordre avant/après à chaque paire. Chaque processus vérifie les empreintes des chaînes dérivées et interprétées, puis chronomètre cinq dérivations de 100 itérations après échauffement. Les deux builds et les corps C++ utilisent `-O2`. Les empreintes concordent pour les quatre variantes.

| Modèle | Avant (ms) | Après (ms) | Écart médian par paire | Paires plus lentes |
| --- | ---: | ---: | ---: | ---: |
| Python statique | 162,75 | 159,87 | −1,02 % | 3/6 |
| Python avec capture | 1 743,92 | 1 749,82 | +0,07 % | 4/6 |
| C++ statique | 77,67 | 77,67 | −0,35 % | 2/6 |
| C++ dynamique | 371,52 | 366,13 | −1,48 % | 1/6 |

Les temps sont les médianes des médianes de processus. Aucun ralentissement systématique ne ressort sur ces modèles de production. Le chronométrage couvre la dérivation seule. [240 mesures individuelles](test-perf-lsystem-cleanup.csv)

## Coût du Lsystem non template avec les rappels déjà installés

La référence est `bd3f253`, qui contient déjà les rappels Python et C++. Quatre paires isolent le passage à un `core::Lsystem` non template. Six nouvelles paires évaluent ensuite le correctif complet face à la même référence. L’ordre avant/après alterne dans chaque série. Chaque processus vérifie la chaîne dérivée et la chaîne interprétée, puis mesure cinq dérivations de 100 itérations après échauffement. Les builds et les corps C++ sont compilés avec `-O2`.

Les profils CPU de quatre secondes par modèle, collectés avant correction, situent le travail dans le matching, la réécriture et, pour le modèle dynamique, l’exécution des règles et les allocations. Le prélèvement ne montre pas de point chaud dominant dans les rappels. Dans le parcours homogène par défaut, une règle statique sans contexte peut appliquer sa production précalculée sans installer la portée réservée aux requêtes de correspondance. Les parcours spécifiques au débogueur, aux règles dynamiques et au matching imbriqué gardent cette portée.

| Série | Modèle | Référence (ms) | Variante (ms) | Écart médian par paire | Paires plus lentes |
| --- | --- | ---: | ---: | ---: | ---: |
| Isolation | C++ statique | 79,35 | 81,14 | 1,82 % | 4/4 |
| Isolation | C++ dynamique | 368,27 | 380,22 | 3,25 % | 4/4 |
| Optimisé | C++ statique | 77,79 | 74,89 | −3,60 % | 0/6 |
| Optimisé | C++ dynamique | 380,31 | 370,91 | −1,66 % | 1/6 |

Les temps sont les médianes des médianes par processus. Les empreintes des chaînes concordent dans les deux séries. [200 mesures individuelles](test-perf-lsystem-homogeneous-hooks.csv)
