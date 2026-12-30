# CNVS-40 — Fenêtre et contrôles

La référence est [la maquette](ui/mockup.html), notamment [Tape](ui/tape.png). Le rendu natif utilise JUCE et les polices IBM Plex Sans embarquées. Les formes sont calculées et dessinées dans l’éditeur. Le processeur publie le tempo et la réduction par deux atomiques. Le dessin du graphe est une première version. La comparaison de son estimation avec le moteur, la reconnaissance à l’aveugle des cinq modes et la mesure à 30 images/s relèvent de CNVS-41.

## Reproduire les captures et les tests de gestes

Depuis la racine, après configuration Release, exécuter les deux commandes suivantes.

```sh
cmake --build --preset release --target converse_plugin_tests
build/release/tests/converse_plugin_tests '[R27],[gesture]'
```

Le répertoire `build/release/tests/tmp/converse_plugin_tests/` contient 15 captures des cinq modes à 75, 100 et 200 %, puis cinq captures des états Motion à 100 % sur Diffuse. Le test vérifie les dimensions, la présence de contenu et le contraste des trois couleurs principales. Il ne détecte pas automatiquement les chevauchements. Les tests de gestes couvrent notamment les deux directions de la première répétition, l’annulation, le passage à Maj pendant un mouvement, les notes et la virgule décimale.

## Vérification visuelle et manuelle

- À 100 %, comparer `tape-100.png` à Tape. Vérifier les dix répétitions, le repère à 375 ms et l’indication de décroissance à 6,8 s. Le rendu des glyphes et l’anticrénelage diffèrent légèrement du navigateur.
- À 75 %, la taille de police reste au moins égale à 12 px. Vérifier en particulier Rate et Sync, les descriptions, les valeurs calées et le libellé Sidechain. À 200 %, vérifier les bords du panneau et la netteté des courbes. Le clic droit offre aussi les tailles intermédiaires et le bypass.
- Dans l’hôte, vérifier la négociation du redimensionnement, le focus de saisie et le retour des raccourcis à l’hôte. Saisir `418,5` sur Time puis `1/8.`, double-cliquer sur le cadran pour quitter le calage. Faire un mouvement horizontal puis vertical sur la première répétition et vérifier que seul Time change. Refaire en commençant verticalement pour Feedback.
- Ouvrir les presets depuis leur nom, verrouiller Mix par son libellé, changer de preset et comparer A/B. Vérifier que le verrou conserve Mix et que le menu de fichiers s’ouvre. L’accessibilité complète et VoiceOver relèvent de CNVS-42.

Les essais Live et REAPER de CNVS-32 portaient sur l’éditeur générique. Ils restent distincts de cette vérification de l’interface native.
