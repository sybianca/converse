# CNVS-51 — Recette finale dans Live et REAPER

## But et périmètre

Version installée pour cette recette — Converse 0.1.0, code `6c24760`, macOS 26.6.2, Live 11 Suite 11.3.43 et REAPER 7.86. Les trois formats sont universels. Les contrôles automatiques figurent dans [la matrice](ARCHITECTURE.md).

## Préparation

1. Relancer les hôtes en mode natif. Faire les cinq essais arm64 avant de passer à Intel. Pour essayer x86_64 sur ce Mac, quitter les hôtes, sélectionner chaque application dans le Finder, ouvrir Lire les informations (⌘I) et cocher « Ouvrir avec Rosetta ». Relancer et vérifier la colonne Type du Moniteur d’activité (Intel). Rejouer les projets en vérifiant le routage et les deux mémoires avant modification. Quitter et rétablir les options initiales. Distinguer Rosetta d’un vrai Mac Intel dans les retours.
2. Le kit local est dans `build/renders/cnvs-51/`. Il reprend les WAV, le preset et le projet témoin de CNVS-32. Pour les régénérer, lancer `python3 tools/host-check.py` et utiliser `build/renders/cnvs-32/`.
3. Créer une session distincte pour chaque couple, avec une seule instance de Converse sur MAIN. Importer les WAV alignés à 0, lecture en boucle de 0 à 8 s, tempo 120 BPM, 48 kHz, pistes à 0 dB et centrées, sans traitement additionnel. Garder KEY inaudible au master.
4. Partir à faible volume. Dans Live, désactiver Warp, régler KEY sur Sends Only et couper ses départs ordinaires. Sur MAIN, sélectionner KEY / Pre FX comme entrée de sidechain dans le périphérique.
5. Dans REAPER, ouvrir le projet fourni puis l’enregistrer sous un nouveau nom. KEY doit avoir son Master send désactivé et envoyer les canaux 1/2 vers MAIN 3/4 à 0 dB. MAIN doit être en quatre canaux. Vérifier les broches Converse : entrée principale 1/2, auxiliaire 3/4, sortie 1/2. Pour CLAP, choisir l’entrée stéréo avec sidechain stéréo si proposée.

## Passage de recette (environ 3 minutes par couple)

Faire ces cinq contrôles dans l’ordre et consigner OK ou l’observation exacte. Repartir du preset de diagnostic pour chaque passage.

1. **Chargement et traitement.** Insérer l’instance, sélectionner A, déverrouiller Mix si nécessaire, cliquer sur le nom du preset en haut au centre puis sur Load… et ouvrir `CNVS-32.converse` (Mix à 0 % volontairement, Duck Dry à 100 %), lancer la lecture. Le son reste stable, sans erreur de chargement, silence inattendu ni indication de latence positive. Les quatre creux de niveau sont audibles/visibles à 1, 3, 5 et 7 s.
2. **Sidechain.** Les creux durent environ 0,5 s et la remontée environ 150 ms. Les événements 1 et 5 s sont déclenchés par KEY gauche, 3 et 7 s par KEY droite. Couper l’envoi de KEY : les creux cessent, le grave reste constant. Rétablir l’envoi : les quatre creux reviennent. Aucun son de KEY ne fuit dans le master.
3. **Bypass.** Réactiver le sidechain. Cliquer sur le mot Converse en haut à gauche, activer puis désactiver Bypass : les creux cessent puis reviennent. Faire de même avec l’activation de l’effet dans l’hôte. En CLAP, vérifier séparément que le bypass interne reste actif quand l’effet REAPER est réactivé, jusqu’à désactivation du bypass interne. Pas de clic marqué, blocage ou changement d’état imprévu.
4. **Latence.** Effet actif, sidechain connecté : résultat attendu 0 échantillon de latence déclarée. Dans Live, activer Delay Compensation et lire l’indication au survol du titre du périphérique. Dans REAPER, lire la colonne PDC de MAIN dans View > Performance Meter. Si l’hôte n’affiche pas de valeur, noter « non affichée » et confirmer l’absence de décalage entre MAIN et la référence directe, sans inscrire une mesure supposée.
5. **Session et preset.** Dans B, ouvrir le navigateur de presets et choisir Plain reply (Mix déverrouillé). Vérifier que le graphe change. Modifier Feedback, puis cliquer sur Undo pour retrouver 45 %. Dans le menu Converse, essayer 125 % puis revenir à 100 % et vérifier que les commandes restent accessibles. Revenir dans A, cliquer sur le libellé Mix pour afficher « Mix • locked », conserver le traitement actif et KEY connecté, puis enregistrer, fermer complètement le projet et le rouvrir. Attendu : A rappelle `CNVS-32`, Mix 0 %, verrou actif et quatre creux ; B rappelle `Plain reply` et Mix 30 %. Aucun dialogue d’erreur ni état perdu. Undo est vide après réouverture.

## Critère de validation

Un passage est validé si les cinq contrôles donnent les résultats attendus, sans anomalie bloquante. Écrire « OK » seulement après fermeture et réouverture du projet. Sinon, inscrire « ÉCHEC » et décrire le contrôle, les étapes de reproduction et le résultat observé. Ne pas retoucher les réglages pour masquer un échec ; joindre une capture ou un petit enregistrement d’écran si l’anomalie est visuelle.

## Tableau de retour

Remplir une ligne par couple et architecture. Utiliser une date et des versions précises ; noter « non exécuté » plutôt que de laisser entendre qu’un passage est validé.

| Architecture | Hôte / version | Format | Exécution | Chargement + creux | Sidechain | Bypass | Latence (valeur ou non affichée) | Réouverture A/B | Verdict / anomalie |
|---|---|---|---|---|---|---|---|---|---|
| arm64 | Live 11.3.43 | AU |  |  |  |  |  |  |  |
| arm64 | Live 11.3.43 | VST3 |  |  |  |  |  |  |  |
| arm64 | REAPER 7.86 | AU |  |  |  |  |  |  |  |
| arm64 | REAPER 7.86 | VST3 |  |  |  |  |  |  |  |
| arm64 | REAPER 7.86 | CLAP |  |  |  |  |  |  |  |
| x86_64 | Live 11.3.43 | AU |  |  |  |  |  |  |  |
| x86_64 | Live 11.3.43 | VST3 |  |  |  |  |  |  |  |
| x86_64 | REAPER 7.86 | AU |  |  |  |  |  |  |  |
| x86_64 | REAPER 7.86 | VST3 |  |  |  |  |  |  |  |
| x86_64 | REAPER 7.86 | CLAP |  |  |  |  |  |  |  |

## Clôture

La recette est terminée lorsque les dix lignes sont renseignées, les échecs sont corrigés puis rejoués, et le résumé des résultats est reporté dans `docs/ARCHITECTURE.md`. Consigner les limites d’accès à une machine ou à une version d’hôte comme non exécutées. Le résultat en hôte est confirmé par l’utilisateur ; ne pas transformer une recette non jouée en validation.
