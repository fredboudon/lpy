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

La reprise de la session 3 avait été bloquée par l'accès en lecture seule
à `.git`. Les commits ont ensuite été effectués par l'utilisateur :
`90fdd06` (compilation native et cache) et `b160177` (contrôles Studio
asynchrones et suivi). La session 4 démarre sur ce dernier commit.

## Session 4 — Paramètres C++ à chaud (18 décembre 2026)

- Contrat scalaire indépendant du langage dans
  `src/cpp/core/runtimeparameters.h` : nom, valeur par défaut et valeur
  courante, variant propriétaire (booléen, entiers 64 bits signés/non
  signés, réel double, texte). Pas de dépendance envers Python.
  Le backend C++ valide également le type et les limites du type C++ déclaré.
- Déclaration C++ opt-in `LPY_PARAMETER(double, growth, 1.5);` à portée
  de namespace. Une référence constante typée expose un slot mutable
  privé dans la bibliothèque. Chaque chargement indépendant a ses propres
  slots et globals. Un ABI POD utilisant `ScalarView` énumère les paramètres
  et écrit un lot validé atomiquement (préparation, commit sans exception,
  discard en cas d'erreur). Aucune valeur STL propriétaire ne traverse
  l'ABI des bibliothèques. La lecture de règle n'effectue ni lookup de nom
  ni callback côté hôte. Aucun changement de grammaire commune.
- `LsystemCpp.runtimeParameters()`, `runtimeParameterValues()`,
  `runtimeParameter(name)`, `setRuntimeParameter(name, value)` et
  `setRuntimeParameters(values)`, en C++ et en Python. En C++, les
  snapshots sont des valeurs propriétaires ; en Python ce sont des dicts
  ou scalaires ordinaires. `CppCompilation.load(overrides)` permet
  d'appliquer les valeurs avant le chargement de l'axiome, des directives,
  des règles statiques et des motifs fixes. Les valeurs sont absentes de
  la clé de compilation. Les déclarations sans macro et les globals
  existants restent compatibles.
- Les mises à jour acquièrent le verrou d'exécution de l'instance et
  invalident la scène calculée seulement après succès. Les règles importées
  ou les copies de modèles et de contextes à hooks partageant leur bibliothèque
  retiennent le snapshot via un lease et interdisent les mises à jour pendant leur
  durée de vie. Une contrainte de motif détachée acquiert un lease temporaire
  pendant son évaluation ; pas de verrou tenu pendant le code de règle.
  Les appels directs empruntés hors moteur doivent être sérialisés par
  l'appelant. Un modèle C++ copié n'est pas une nouvelle instance mutable ;
  charger une nouvelle bibliothèque via Compilation pour ce cas.
- Une mise à jour ne modifie pas rétroactivement l'axiome, les arbres,
  les valeurs chargées des directives ni les successeurs statiques. Run et
  Rewind utilisant le même artefact chargent une bibliothèque neuve avec
  les valeurs courantes comme overrides ; Step continue l'instance.
  Un nouvel artefact (dont source modifiée) ou reload réussi remet les
  valeurs par défaut ; reload échoué conserve les valeurs et le modèle.
  Les autres globals sont réinitialisés normalement à chaque chargement.
- Choix d'architecture : préférer les slots natifs aux callbacks vers une map
  hôte (lookup et traversée de frontière par lecture) ou aux wrappers
  atomiques/verrous par production (complexité des chaînes et cohérence
  par dérivation). Le contrat scalaire propriétaire pourra servir à un backend
  Julia avec son transport propre. Les widgets, plages métier, catégories
  et la persistance JSON sont reportés à la session 5.
- Exemple `share/examples/lcpp/runtime_parameters.lcpp` et pilote Python
  `runtime_parameters.py` : surcharge de la longueur initiale, puis
  modification du facteur de croissance entre deux pas, sans compilation.
  Tests dans `test/test_cpp_runtime_parameters.py`, `test/core/lsystem.cpp`
  et `test/test_studio_backend.py` ; benchmark autonome
  `benchmarks/backend-performance/runtime_parameters.py`.
- Agents : Astra 6.3 High pour l'analyse architecturale et un autre Astra
  6.3 High pour la revue indépendante ; Sol 6.2 Medium pour les slots/ABI
  (intégration CompiledModel et fin du macro par l'agent principal), les
  bindings et les tests/exemple ; Sol 6.2 Low pour les scripts de validation,
  la documentation et le benchmark. L'agent principal a intégré le moteur,
  les leases, le cycle Studio, la correction du cache test et les validations.
  La revue a détecté et fait corriger une référence temporaire pendante
  dans les valeurs par défaut, le default string nullptr, la concurrence
  des prédicats détachés et la compatibilité de l'overload load() existant.
  Elle n'a pas relevé de blocage restant après les corrections.

### Vérifications après modification

- Builds Release reconstruits dans les trois configurations établies en
  session 3. CTest final, y compris les tests natifs d'ownership, de copie
  et du verrou concurrent : 11/11 en Python 3.12, 11/11 en Python 3.14,
  9/9 sans bindings.
- Le premier passage ciblé puis les premières suites complètes ont montré
  un échec du test de cache : la fixture compilait dans la phase setup de
  pytest, et la variable d'environnement `PYTEST_CURRENT_TEST` changeait
  à la phase call. Ce changement invalide légitimement le cache de la
  session 3. Reproducer hors pytest : changer cette variable retourne
  isCurrent=false, la restaurer retourne true ; sans changement de
  l'environnement les loads et mises à jour restent courants. La
  compilation du test a été déplacée dans sa phase call, et l'assertion
  isCurrent et le test par wrapper compilateur ont été conservés.
  Passage ciblé final : 26/26 sur chacun des deux Python.
- Les suites complètes finales passent sur les deux versions :
  Python 3.12, 791 réussites en 171,90 s ; Python 3.14,
  791 réussites en 169,59 s. Chaque suite signale 269 avertissements,
  aucun échec. Les premières suites comptaient 789 réussites et un échec
  de mise en place du test décrit ci-dessus sur chaque version ; le
  dernier passage inclut en plus le test d'interprétation à chaud.
- Validation GUI Qt hors écran comme la session 3 ; test historique
  `test/test_ui.py` exclu conformément à la CI. Pas de validation
  Windows/macOS OpenGL interactive ou Julia. Les consommateurs C++ doivent
  être reconstruits avec les nouveaux layouts de classes.

### Mesures de performance

Benchmark comparatif `benchmarks/backend-performance/runtime_parameters.py` :
deux modèles équivalents (global double ordinaire et runtime parameter
double), même production typée et résultat, 50 000 modules × 8 pas,
8 répétitions par variante avec alternance de l'ordre. Compilation et
vérification des résultats hors chronométrage. Builds Release macOS arm64,
compilateur natif /usr/bin/c++, SDK 14.5, sans autre suite de test concurrente
au moment de la mesure. Temps par production en nanosecondes :

| Environnement | Global (médiane, plage) | Paramètre (médiane, plage) | Écart apparié médian |
| --- | ---: | ---: | ---: |
| Python 3.12 | 508,51 [501,21 ; 518,15] | 511,95 [502,78 ; 534,59] | +4,05 ns (+0,80 %) |
| Python 3.14 | 511,60 [498,84 ; 522,58] | 511,81 [495,94 ; 527,47] | +0,13 ns (+0,03 %) |

Les plages se chevauchent ; aucun surcoût important n'est détecté sur ce
cas de production dynamique simple. Le benchmark mesure le moteur de
dérivation complet, pas l'accès isolé au slot. Il ne couvre ni les motifs
contraints (lease temporaire), ni le coût des mises à jour elles-mêmes.
Le benchmark vérifie la même sortie avec la valeur par défaut et la valeur
obtenue après modification à chaud. L'exemple exécuté sur les deux versions
produit une longueur initiale de 3,0, puis 4,5 et 9,0 après mise à jour
de growth à 2,0.

### Commits locaux

La reprise a confirmé la validation des trois configurations CTest et
les preuves de validation des deux suites Python. La revue ciblée
supplémentaire a vérifié l'ABI, les écritures atomiques, la durée de vie
des bibliothèques et les lectures dans les hooks après une mise à jour.
Astra 6.3 High a revu le cœur natif et Sol 6.2 Medium a revérifié les
bindings, Studio, l'exemple et les résultats du benchmark.

Sur `multilanguage-gui`, le commit `5a43a8d` ajoute le contrat natif,
les slots et les bindings. Le commit d'intégration suivant ajoute le
cycle Studio, l'exemple, le benchmark et le suivi. Aucun push.

## Session 5 — Contrôles et JSON

- Le compagnon du document C++ est nommé d'après le chemin complet du source.
  `forest.lcpp` utilise `forest.lcpp.json` dans le même répertoire. Studio
  réutilise `LsystemParameters`, les catégories ordonnées et le schéma
  `lpy` 1.0. Les booléens, les entiers signés et non signés, les réels
  finis et le texte UTF-8 sont validés. Les catégories conservent leur nom,
  l'ordre, les bornes, la précision et la métadonnée `enabled`.
  La table édite les valeurs. Les déclarations C++ définissent les noms et
  types, et le fichier JSON définit le regroupement et les bornes métier.
- Le premier chargement réussi peuple les contrôles. Les valeurs du compagnon
  s'appliquent avant la construction de l'axiome. Une édition agit sur le
  moteur présent entre deux opérations et ne change pas la clé de compilation.
  Run et Rewind réévaluent les expressions de chargement avec les valeurs
  courantes. Une modification externe du compagnon redémarre le moteur au
  prochain lancement sans empêcher la réutilisation de la bibliothèque.
  Les contrôles sont désactivés pendant une opération ou après une modification
  du source, jusqu'à la publication d'un modèle valide.
- Les sauvegardes écrivent les valeurs explicitement configurées ou éditées,
  avec leurs catégories. Les autres paramètres suivent les défauts C++.
  Enregistrer sous reprend le compagnon et confirme une collision.
  Une empreinte du contenu détecte les changements externes même si la taille
  et la date du fichier sont identiques. En cas de conflit, Enregistrer sous
  permet de préserver les éditions dans un document distinct.
  La récupération préserve les valeurs non sauvegardées et protège le
  compagnon principal. Le JSON est préparé avant d'écrire le source et publié
  par remplacement atomique. Studio restaure le source si le remplacement
  du JSON échoue. Les deux fichiers restent deux entrées du système de fichiers
  et un arrêt brutal entre les écritures peut les désynchroniser.
- Le module `openalea.lpy.lsysparameters.native` fournit
  `read_parameters`, `write_parameters` et `load_cpp_model`. Ce dernier
  applique le même compagnon sans ouvrir Studio. Le chargement Python
  historique et les points d'entrée généraux gardent leurs conventions.
  Les diagnostics JSON citent le chemin et, selon l'erreur, le champ ou la
  ligne. Un compagnon invalide préserve le moteur, l'arbre et la scène valides
  précédents. [Utilisation et exemple JSON](doc/user/integration.rst#cpp-parameter-companion).
- Sol 6.2 High a réalisé l'éditeur Qt et un second Sol 6.2 High a réalisé
  le compagnon et ses tests hors GUI. Un troisième Sol 6.2 High a effectué
  la revue indépendante. L'intégration a corrigé trois cas issus de cette
  revue. Une conversion vers `float` C++ peut dépasser la borne métier.
  Un compagnon peut changer à taille et date identiques. Une récupération
  peut rencontrer un compagnon principal modifié depuis son ouverture.

### Vérifications

- CTest Release 11/11 avec bindings pour Python 3.12 et 3.14 et 9/9
  avec `LPY_BUILD_PYTHON=OFF`. Les tests de Studio utilisent Qt hors écran
  et le vrai backend C++ avec une visionneuse instrumentée.
- Les suites complètes sur les kernels reconstruits passent à 821 tests
  chacune, avec 317 avertissements et aucun échec (181,60 s en Python 3.12
  et 179,05 s en Python 3.14). Le test historique `test/test_ui.py` est exclu
  comme en CI. Les 30 tests dédiés passent également en isolation en
  Python 3.14.
- Les tests ciblés couvrent les types, les valeurs par défaut, le JSON,
  la restauration du document, les diagnostics, le changement de backend
  et la validation hors Studio. Ils vérifient par comptage du pilote
  l'absence de recompilation après une édition scalaire. Ils couvrent aussi
  les débordements de plage après arrondi, le zéro signé et les conflits de
  sauvegarde ou de récupération.
- Le lien compagnon n'est pas appliqué par défaut aux anciens points
  d'entrée du moteur. L'édition de catégories et de plages se fait dans
  le compagnon JSON. Les objets graphiques, les contrôles OpenGL interactifs
  et le comportement Windows restent hors des validations de cette session.

### Commits locaux

`6c86140` introduit le compagnon JSON scalaire et le chargement hors
interface. Le commit suivant intègre les contrôles et les sauvegardes
Studio, les tests et la documentation.

## Session 6 — Objets PlantGL

- `LPY_PARAMETER` accepte les handles `Appearance`, `Curve2D`, `Function`
  et `Geometry`, avec une valeur par défaut vide et typée. Le moteur copie
  les objets entrants et renvoie des copies via les bindings. Les valeurs
  émises gardent leurs ressources en vie. Un rendu déjà publié conserve
  ses objets après remplacement du paramètre ou destruction du moteur.
- Les mises à jour graphiques réutilisent la transaction, la garde d'exécution
  et les leases des scalaires. La bibliothèque du modèle n'a pas besoin de
  lier PlantGL. Elle retient ses objets via l'ABI natif et la courbe source
  d'une fonction est quantifiée à l'application côté hôte. Les productions
  ne passent pas par Python pour évaluer la fonction.
- Studio liste les slots déclarés dans le panneau des paramètres et s'appuie
  sur les éditeurs PlantGL disponibles pour les matériaux, courbes, fonctions
  et patchs NURBS. L'import JSON accepte les autres géométries compatibles
  et les textures. Les modifications et l'effacement s'appliquent au moteur
  sans recompilation. Un dialogue ouvert avant un changement d'onglet ne
  peut pas publier dans le document suivant.
- Le compagnon conserve les objets nommés dans les catégories
  `LsystemParameters`, sous la forme `NativeGraphic`. Les chemins relatifs
  d'images sont résolus depuis le fichier qui les contient. Enregistrer sous
  préserve ces références. `load_cpp_model()` charge le même fichier hors
  Studio. Les palettes indexées et `NurbsPatch3D` Python restent en dehors
  des slots C++. Les géométries sans éditeur compatible s'importent en JSON.
- Astra 6.3 High a implémenté le transport natif et les bindings.
  Sol 6.2 High a réalisé le compagnon et ses tests. Un second Sol 6.2 High
  a effectué la revue indépendante. La revue a reproduit la perte du rayon
  d'une sphère avec la copie Python, l'impossibilité de réutiliser les objets
  renvoyés par le binding et le coût d'un stride excessif pour une fonction.
  L'intégration utilise la copie PlantGL, corrige l'extraction des objets
  du binding et borne l'échantillonnage des courbes paramétriques.

### Vérifications

- CTest avec bindings 11/11 sous Python 3.12 et 3.14. CTest sans
  bindings 9/9, dont le cas natif qui conserve une scène après remplacement
  du matériau et destruction du moteur.
- Les deux suites complètes passent à 845 tests (337 avertissements),
  avec le test historique `test/test_ui.py` exclu comme en CI. Les 24 tests
  dédiés passent également en isolation sous Python 3.12. Ils couvrent
  le transport et la propriété des objets, la réinjection des snapshots,
  le calcul de fonction, le rendu et l'aller-retour JSON. Un compteur
  vérifie l'absence de recompilation après une édition graphique.
- Sur macOS, la visionneuse OpenGL externe de Studio produit deux PNG de
  605 × 290 pixels distincts avant et après modification du matériau.
  Les parcours d'édition et de sauvegarde sont aussi testés sous Qt hors
  écran. Les éditeurs OpenGL de chaque plugin, Windows et Linux
  n'ont pas fait l'objet d'une validation interactive.

### Commits locaux

`04bd4d8` ajoute le format JSON et `26afa70` le transport natif.
Le commit d'intégration ajoute Studio, l'exemple et la documentation.

## Session 7 — Consolidation

- Le test de coexistence ouvre deux documents dont les déclarations de
  langage priment sur les extensions. Il modifie un scalaire et un matériau
  C++, sauvegarde le document C++ en arrière-plan avec un onglet Python
  actif, puis rouvre les deux. Les mêmes arbres, scènes et couleurs sont
  vérifiés dans Studio et avec les chargeurs hors interface.
- Le test de registre vérifie qu'un identifiant de langage tiers résolu est
  transmis à sa fabrique Studio et que son extension apparaît dans les
  filtres. La résolution native est simulée dans ce test. Les fixtures
  CTest couvrent séparément le registre natif et la dérivation d'un backend
  minimal. [Guide d'intégration d'un backend tiers](doc/extension/studio.rst).
- Sol 6.2 Medium a ajouté les tests d'intégration. Un second Sol 6.2 Medium
  a rédigé le guide et un troisième a effectué la revue indépendante.
  La revue a conduit à vérifier le succès de chaque contrôle de cache
  chronométré. Aucun changement de production n'a été nécessaire.

### Mesures de régression

Comparaison des builds Release `349cae0` (session 5) et `4866bdf`
(session 6) sur le même Mac arm64. Python 3.12, environnement
`plantgl-devel`, `/usr/bin/c++` et SDK 14.5 pour les deux. Le script
[studio_workflows.py](benchmarks/backend-performance/studio_workflows.py)
est exécuté sur les kernels isolés dans l'ordre référence, Studio,
Studio, référence. Chaque exécution prend neuf mesures par opération.
La dérivation utilise 20 000 modules et cinq pas. Les nombres sont les
médianes des médianes de ces deux passages, en millisecondes.

| Opération | Référence | Studio |
| --- | ---: | ---: |
| Dérivation Python | 81,070 | 81,485 |
| Dérivation C++ | 50,467 | 50,337 |
| Revalidation du cache C++ | 184,342 | 176,603 |
| Chargement d'un artefact C++ | 41,340 | 40,625 |
| Interprétation PlantGL de 63 formes | 0,223 | 0,222 |

Les plages observées se chevauchent pour les cinq opérations.
Ce scénario ne montre pas de ralentissement net. L'interprétation mesure
la construction CPU de la scène, hors OpenGL. Le chargement exclut le
déchargement. La revalidation du cache inclut le prétraitement effectué
en arrière-plan dans Studio. Le scénario commun aux deux versions n'isole
pas le coût des fonctions ou des copies d'objets PlantGL.

### Vérifications

- CTest 11/11 avec bindings dans les deux environnements Python. CTest
  9/9 sans bindings, dont le registre et le backend d'exemple natifs.
  Les deux tests d'intégration nouveaux passent sous Python 3.12 et 3.14.
- Les suites Python complètes passent à 847 tests dans chacun des deux
  environnements (344 avertissements, aucun échec). Le test historique
  `test/test_ui.py` est exclu comme en CI.
- Les exemples et références du guide ont été vérifiés à partir du dépôt.
  Sphinx et docutils sont absents des environnements locaux consultés.
  Le rendu complet de la documentation reste à vérifier.

### Environnement de validation

Les builds de la session 6 se trouvent dans `/private/tmp/lpy-s6-312`,
`/private/tmp/lpy-s6-314` et `/private/tmp/lpy-s6-OFF`. Pour reproduire la
validation avec bindings sur cet hôte, choisir la variante 312 ou 314 :

```sh
variant=314
envname=lpy14  # plantgl-devel pour 312
export CONDA_PREFIX="$HOME/Develop/miniforge3/envs/$envname"
export PATH="$CONDA_PREFIX/bin:$HOME/Develop/miniforge3/envs/plantgl-devel/bin:$PATH"
export SDKROOT="$HOME/Develop/SDK/MacOSX14.5.sdk"
export CXX=/usr/bin/c++
export QT_QPA_PLATFORM=offscreen
build_dir="/private/tmp/lpy-s6-$variant"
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

## Revue de la CI de la PR #52 — 21 décembre 2026

Les deux workflows ont construit leurs binaires ; les échecs des jobs
terminés proviennent des tests, pas de la résolution des dépendances Conda
ni de la compilation CMake du projet.

- [Backend CI](https://github.com/fredboudon/lpy/actions/runs/50767433174) :
  Linux et macOS Intel réussissent avec et sans bindings ; Windows réussit
  sans bindings. Windows avec Python : 810 tests réussis, 33 ignorés et
  quatre échecs de diagnostics C++ sur des noms contenant des accents.
- [OpenAlea CI](https://github.com/fredboudon/lpy/actions/runs/50767434219) :
  macOS Intel réussit ; Windows rencontre les quatre mêmes échecs (772
  réussites, 33 ignorés) ; Ubuntu rencontre 14 échecs (781 réussites,
  14 ignorés) dans les tests qui utilisent `compiler_gate`. Les jobs macOS
  ARM annulés ne fournissent pas de résultat ni de journal exploitable.
- **Windows.** `cl.exe` renvoie notamment l'octet OEM `0x8a` pour `è` dans
  les diagnostics. Le transfert brut des octets vers Python provoque une
  `UnicodeDecodeError` au lieu du `RuntimeError` attendu. La sortie du
  compilateur est maintenant convertie en UTF-8 : UTF-8 valide préservé,
  décodage OEM pour les diagnostics Microsoft non UTF-8, puis fallback
  sur l'encodage local. Les tests existants conservent leurs assertions
  sur le chemin Unicode et la ligne. Un test POSIX ajoute une sortie
  volontairement non UTF-8.
- **Ubuntu / paquet Conda.** Le préfixe de test Conda mesure 253 caractères,
  soit plus de 256 avec `/bin/python`. Le shebang `#!{sys.executable}` du
  faux driver dépasse la limite du noyau ; `QProcess` signale donc
  `execve: Exec format error`, avant tout appel au compilateur. Le driver
  utilise maintenant `#!/bin/sh` puis `exec` vers l'interpréteur Python
  avec des arguments protégés. Le comptage, la barrière de compilation et
  l'annulation restent identiques. Un nouveau test reproduit un chemin
  d'interpréteur de plus de 256 octets contenant des espaces.

Aucune exclusion supplémentaire dans les suites et aucun changement des
workflows ou de la recette Conda ne sont nécessaires pour ces causes.

Validation locale après reconstruction Release sur macOS ARM : CTest
11/11 en Python 3.12 et 3.14, 9/9 sans bindings ; 77 tests ciblés réussis
en Python 3.12, dont les deux nouveaux cas et les parcours Studio concernés.
La suite pytest complète Python 3.14 (hors `test/test_ui.py`, comme en CI)
passe avec 849 réussites, 344 avertissements et aucun échec (192,41 s).
Le décodage OEM de Windows et le paquet Conda Linux doivent encore être
confirmés par les prochains jobs de CI.
