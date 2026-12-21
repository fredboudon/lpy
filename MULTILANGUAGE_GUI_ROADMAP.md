# Feuille de route multilangage de L-Py Studio

## Objectif

Créer, éditer, enregistrer et exécuter des documents Python et C++ dans les mêmes
fenêtres de Studio. L'ajout d'un backend doit passer par son enregistrement et
les interfaces partagées. Les workflows Python existants et l'exécution hors GUI
restent des critères de validation à chaque étape.

## Architecture

- **Cœur**. Le registre de chargement décide de la langue à partir de la source
  et du nom d'origine. Une déclaration `%language` prime sur le suffixe.
  La résolution sans chargement permet d'ouvrir un brouillon sans exécuter ses
  règles. Studio conserve un backend par défaut pour les sources historiques
  sans déclaration ni suffixe connu. Le chargement hors GUI conserve sa
  résolution stricte.
- **Studio**. Un `StudioBackend` décrit l'identifiant du cœur, les capacités et
  la fabrique de simulation. Le registre Studio associe chaque langue résolue à
  son adaptateur. Une simulation reste associée à un fichier ou brouillon, un
  document Qt et une instance moteur. Une modification explicite de langue devra
  passer par un remplacement contrôlé de la simulation et préserver le texte.
- **Édition et simulation**. La fenêtre pilote les onglets, la visionneuse et les
  tâches. La simulation Python conserve ses traductions, le débogueur, le profilage
  et la console. L'éditeur C++ possède sa coloration, ses commentaires et son
  encodage UTF-8. Les capacités pilotent la disponibilité des
  commandes. Les opérations communes pourront être extraites à mesure que le
  second adaptateur en confirme la sémantique. Quand le langage déclaré change,
  Studio remplace l'adaptateur à la prochaine exécution ou sauvegarde. Il
  conserve le document Qt et l'état de l'adaptateur précédent jusqu'à une
  sauvegarde ou un rechargement réussi.
- **Paramètres**. Les widgets éditent des valeurs. `LsystemParameters` et son
  JSON actuel fournissent le modèle de données et la persistance à réutiliser.
  Chaque backend décide comment appliquer un instantané au moteur. Le chargement
  et l'enregistrement Python conservent les blocs intégrés et leurs conventions
  historiques. En C++, `LPY_PARAMETER` déclare des slots scalaires typés,
  indépendants pour chaque chargement de bibliothèque ; le moteur permet de lire
  et de modifier leur valeur sans compilation. Run et Rewind réutilisent les
  valeurs courantes si l'artefact compilé reste le même ; un chargement
  indépendant ou un nouvel artefact repart des valeurs par défaut. Le choix du
  lien avec le document C++ repose sur un compagnon `<source>.json` qui
  réutilise les catégories et le schéma de `LsystemParameters`. Les widgets
  éditent les valeurs scalaires à chaud. Le même fichier s'applique hors Studio
  avec `load_cpp_model`. Les catégories regroupent aussi les apparences,
  courbes 2D, fonctions quantifiées et géométries PlantGL nommées pour les
  slots graphiques C++.
- **Concurrence**. L'interface et les documents Qt restent sur le thread GUI.
  Une tâche de compilation reçoit désormais un instantané de source, de chemin,
  de génération et de l’environnement du compilateur. Les valeurs scalaires
  natives sont indépendantes de cet instantané de compilation ; leur application
  est coordonnée avec les opérations du moteur, et les règles qui partagent
  une bibliothèque retiennent un snapshot stable.
  La publication vérifie la génération et l'identité de l'onglet. Le moteur, les
  arbres et les objets natifs doivent garder leur bibliothèque compilée vivante
  jusqu'à la fin des opérations et à la destruction des valeurs associées.
  Vérifier la libération du GIL des bindings concernés et la coopération avec
  l'annulation avant de déplacer le chargement ou le calcul. Les productions C++
  lisent les valeurs natives sans appel Python.

## Sessions et validation

| Session | Tâches | Dépendances et critères de validation |
| --- | --- | --- |
| 0 — Préparation | Relever l'environnement et l'état initial. Cartographier les points d'entrée et les écarts Python/C++. Documenter l'ordre des travaux. | Repartir du commit courant. Reproduire une référence pour les deux moteurs et lancer Studio dans l'environnement disponible. |
| 1 — Adaptateur Python | Exposer la résolution du cœur sans chargement. Ajouter le registre Studio, l'association par onglet et la description des capacités. Adapter les points d'entrée Python. | Session 0. Vérifier la priorité du header, l'indépendance de deux documents, le cycle édition/enregistrement/exécution et les blocs Python hérités. Vérifier que les suites Python et C++ passent. |
| 2 — Documents C++ ✓ | Brancher `LsystemCpp`, ajouter la création et les filtres, sélectionner les règles d'édition C++ et traiter les changements de langue lors d'une réouverture ou d'une édition. Préserver la source UTF-8 et le chemin de diagnostic. Connecter une première exécution avec rendu PlantGL. | Vérifié avec `share/examples/lcpp/branching.lcpp` à côté d'un modèle Python. Les tests couvrent les erreurs de compilation, les changements de langage et le retour aux paramètres Python. |
| 3 — Interaction et compilation ✓ | Définir les contrôles compatibles pour les deux moteurs, isoler la compilation, transmettre les diagnostics vers Qt, sécuriser la publication et l'annulation. | Session 2. Tester la réactivité pendant une compilation, l'invalidation par édition ou fermeture, l'annulation et le maintien du dernier résultat valide après un échec. |
| 4 — Paramètres C++ à chaud ✓ | Définir un contrat natif d'application et de lecture des paramètres. Vérifier l'ownership des valeurs et les points sûrs de mise à jour. | Validé : deux suites pytest complètes (791/791 chacune), CTest avec Python 3.12, 3.14 et sans bindings ; exemple avec changement scalaire sans recompilation ni callback Python et mesures de performance consignées dans le suivi. |
| 5 — Contrôles et JSON ✓ | Réutiliser les scalaires, catégories et schémas de `LsystemParameters`. Définir le chargement et l'enregistrement des paramètres du document C++. | Session 4. Tester valeurs par défaut, types, aller-retour JSON, diagnostics et utilisation identique hors GUI. |
| 6 — Objets graphiques ✓ | Connecter matériaux, courbes, fonctions et objets PlantGL au stockage et au transport natif. | Sessions 4 et 5. Vérifier rendu, durée de vie après remplacement et aller-retour des objets. |
| 7 — Consolidation ✓ | Étendre les tests d'intégration, mesurer les régressions et documenter l'ajout d'un backend tiers. | Sessions 1 à 6. Tester les workflows des deux langages, la coexistence des onglets et la dérivation hors GUI. |

## Références

- [Feuille de route du cœur](MULTILANGUAGE_ROADMAP.md) et [suivi du cœur](MULTILANGUAGE_PROGRESS.md)
- [Contrat d'exécution des backends](doc/backend-execution-contract.md) et [sélection du langage](doc/user/integration.rst)
- [Suivi Studio et reprise](MULTILANGUAGE_GUI_PROGRESS.md)
