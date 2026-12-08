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
