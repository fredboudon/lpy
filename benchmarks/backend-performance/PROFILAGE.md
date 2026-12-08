# Profilage de test_perf

Le comparatif initial est dans [COMPARATIF.md](COMPARATIF.md). Les mesures ci-dessous reprennent le même build Release, le même Apple M4 Pro et les mêmes modèles. Les temps de dérivation sont mesurés après chargement.

Le [profilage du port dynamique](PROFILAGE-DYNAMIQUE.md) reprend les mesures après réduction des allocations à l’émission.

## Diagnostic

Deux captures de cinq secondes, à un intervalle de 1 ms avec `sample`, ont été prises pendant des dérivations répétées de `test_perf`. Le modèle C++ était compilé avec `-O2`. Sur les 3 781 échantillons de dérivation C++, 1 712 passent par l’application du corps de règle et 838 par la fonction générée qui produit `C(0)`. Les piles montrent des allocations dans les captures, la conversion des paramètres et le stockage du résultat temporaire.

Les deux modèles produisent 21 000 modules, dont 20 000 modules `C` réécrits pendant 99 étapes. Le port C++ initial appelle le corps de la règle et reconstruit `C(0)` à chacune de ces 1 980 000 applications. La flèche `C(x) --> C(0)` du modèle Python utilise déjà une production statique.

## Corrections

- Les correspondances linéaires transfèrent les captures intermédiaires et réutilisent leur stockage. Une production d’un module est insérée directement dans l’arbre de destination.
- Le passage entre le modèle compilé et le moteur utilise un tampon local pour les appels jusqu’à quatre paramètres ou captures. Au-delà, le stockage s’agrandit comme auparavant.
- Le parseur `.lcpp` reconnaît les successeurs `-->` et `-static->` à partir de l’AST commun. Sur un successeur sans argument ou avec des arguments littéraux numériques ou booléens, le chargeur prépare la production une fois et utilise le chemin statique commun. Les successeurs calculés peuvent utiliser leurs captures. La flèche `-static->` demande une évaluation au chargement.

## Comparatif relancé

| Dérivation, en ms | Python actuel | C++ par défaut | C++ `-O2` avant | C++ `-O2` après |
| --- | ---: | ---: | ---: | ---: |
| Ramification, 8 itérations | 0,344 | 0,861 | 0,412 | 0,353 |
| Koch, 7 itérations | 7,18 | 15,69 | 6,44 | 5,19 |
| Contexte gauche `<<` | 0,117 | 0,355 | 0,129 | 0,107 |
| `test_perf`, port dynamique inchangé | 156 | 1 608 | 922 | 579 |
| `test_perf`, port avec le même successeur statique que Python | 156 | 79,5 | | 77,1 |

Sur le port dynamique inchangé, la dérivation C++ `-O2` baisse de 37 %. En appliquant la même optimisation statique que Python, elle passe à 77 ms contre 156 ms. Les variantes produisent les mêmes 21 000 modules et les mêmes arguments. Les trois autres charges conservent leurs sorties, dont les 511 formes et leurs boîtes englobantes pour PlantGL. La construction de cette scène prend 0,781 ms en C++ `-O2` et 1,280 ms en Python. La compilation reste comprise dans les mesures de chargement du CSV.

Relancer les quatre charges avec les commandes du [comparatif initial](COMPARATIF.md). Pour mesurer le [port statique](models/test_perf-static.lcpp) dans le même environnement, lancer le banc avec `--worker` et les chemins absolus du modèle et du fichier de résultats. Utiliser successivement le compilateur par défaut et le script `CXX` qui ajoute `-O2`.

Les [mesures après profilage](comparatif-apres-profilage.csv) contiennent les médianes et les valeurs des lots.
