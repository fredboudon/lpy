# Mutualisation de LsysContext

Les backends Python et C++ utilisent désormais le même cycle de remise à zéro, les mêmes réglages d’exécution et le même point d’entrée pour les hooks. La sélection interactive fait partie de la dérivation commune. Un backend qui construit ses règles en mémoire peut utiliser le moteur avec un contexte et un adaptateur de tortue. Le test natif `run_with_a_minimal_backend` illustre cette intégration. [Contrat d’intégration](user/integration.rst) · [Backend de test](../test/core/lsystem.cpp)

## Comportements mutualisés

| Comportement | Code commun | Adaptation du backend |
| --- | --- | --- |
| État d’exécution et `clear()` | Direction, groupe, itération, arrêt, affichage, animation, déclarations et tampon de production. Le pas d’animation se lit et s’écrit atomiquement. | Deux points de nettoyage facultatifs pour les données du langage. Le rechargement Python restaure ses dictionnaires publics sur place et restaure les paramètres de sa tortue. |
| Hooks | `invokeHook(HookEvent)` est appelé par les chemins communs de dérivation, d’interprétation et de rendu. Le fournisseur de scène calcule la scène à la demande. | Python adapte l’arité, les retours et les objets tortue. C++ appelle les fonctions compilées. Le résultat commun distingue un remplacement de scène, une invalidation et un instantané de secours. |
| Options | Le contexte possède le catalogue d’exécution. La déclaration des modules et les modes de matching utilisent les mêmes définitions. | Chaque backend fournit le moteur de matching à configurer et peut ajouter des options de compilation ou de tortue. Python applique les options à l’activation du contexte. C++ peut les appliquer explicitement avec `activateOptions()`. |
| Déclarations | Application des listes analysées, suppression, échelle et publication des déclarations et alias préparés. | Chaque chargeur résout ses paramètres, ses valeurs et les expressions de son langage. Python installe sa table d’adaptation avant de modifier les métadonnées. |
| Sélection | État, message, rafraîchissement et insertion des modules `X` avant l’itération qui consomme la sélection. | Un visualiseur fournit la sélection. Un hook natif peut appeler `event.requestSelection(message)`. |
| Requêtes de contexte | Le moteur de matching fournit le curseur. Une portée locale au thread restaure le curseur précédent à la sortie d’un appel imbriqué, y compris sur exception. | Python expose le curseur aux fonctions de son espace de noms et remplit un dictionnaire de captures. Le code compilé C++ transmet le curseur explicitement. |
| Production | `executeProduction()` réinitialise le tampon, appelle le corps de la règle, puis assemble les émissions `nproduce` et le retour. Le core choisit entre le tampon séquentiel et un tampon par application parallèle. | Le backend appelle le corps de la règle et convertit son retour. L’option multicœur historique de Python passe par le core et les règles Python restent sur le thread appelant. |

## Points d’entrée pour un backend

- `SystemExecution<Backend, Rule, ModuleArguments>` fournit la façade. `backendContext()` lui donne le contexte du système et `commandInterpreter()` lui donne l’adaptateur vers PlantGL. L’interpréteur par défaut gère le parcours, les hooks et les requêtes de tortue.
- `MatchingRule` prend en charge le passage du matching à la production. Le backend fournit les types et les conversions de captures, puis appelle son corps de règle dans `executeProduction()`.
- Un chargeur texte ajoute `reloadModel(source, filename)`. `read()` et `setCode()` passent par ce point. `makeBackendModule()` fournit la construction des modules typés et `invokeHook()` adapte les hooks du langage si le backend en propose.

La pile des contextes actifs et le registre de modules restent partagés à l’échelle du processus. Les options de matching conservent leur portée statique par moteur. La production C++ parallèle utilise un tampon local à chaque application déclarée compatible. Exécuter plusieurs systèmes indépendants avec leurs propres options et déclarations en parallèle demanderait de revoir la portée de ces registres. [Pile des contextes](../src/cpp/core/lsyscontext.cpp) · [Exécution parallèle](../src/cpp/core/ruleexecution.h)

Depuis Python, `Lsystem.addRulesFrom(LsystemCpp)` copie les règles de production natives. La validation de toutes les sections précède la copie. Si le système source contient une décomposition ou une interprétation d’un autre backend, le lot est rejeté. Une production C++ déjà importée dans `Lsystem` peut aussi être recopiée dans `LsystemCpp`. Une règle Python reste réservée à `Lsystem`.

Pour une production native importée, déclarer la règle parallélisable sur le système C++ source avant la copie, puis régler `productionThreadCount` sur `Lsystem`. Le core vérifie les règles sélectionnées, y compris celles du groupe zéro, et le stockage de l’arbre après les requêtes de tortue. Une règle Python sélectionnée ou un module à stockage Python maintient toute l’étape sur le thread appelant. Les hooks Python s’exécutent sur ce même thread, y compris quand une étape de production utilise des workers.

## Vérification

- La suite Python couvre la restauration après un rechargement en échec, les hooks de scène, `GetPos`, la sélection sur les deux backends, la restauration d’une requête après une exception imbriquée et la parité de `nproduce` en production parallèle.
- Les tests CMake couvrent l’intégration Python embarquée et la dérivation native. Un projet externe compilé avec `find_package(LPy CONFIG REQUIRED)` et `LPy::cpp` utilise le SDK installé sans Python. Il exécute un backend minimal et compare une production `.lcpp` avec un et quatre threads.
- La validation d’exécution multithread porte sur le chemin C++ du core. Côté Python, les tests activent l’option multicœur et vérifient que le matching et les règles conservent le comportement séquentiel.
