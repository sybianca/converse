# CNVS-42 — Essai VoiceOver sur Mac

L’objectif est de régler Converse sans souris et sans avoir besoin de regarder l’écran. Les commandes de Converse gardent leur nom anglais. La voix et les intitulés des rôles dépendent des réglages de macOS.

## Préparation

1. Ouvrir `build/release/tests/Converse VoiceOver.app`. Cette fenêtre utilise le processeur et l’éditeur du plugin sans périphérique audio ni hôte. Elle démarre à 120 BPM avec le preset Second-hand reel. Quitter et rouvrir l’application rétablit ces conditions.
2. Activer VoiceOver avec **Commande + F5** (ajouter Fn si nécessaire). Dans cette fiche, **VO** désigne **Contrôle + Option** avec la configuration par défaut. [Activation de VoiceOver, Apple](https://support.apple.com/fr-fr/guide/voiceover/vo2682/mac).
3. Parcourir les éléments avec **VO + →** et **VO + ←**. Si la voix s’arrête sur un groupe, entrer avec **VO + Maj + ↓** et ressortir avec **VO + Maj + ↑**. Utiliser **VO + Espace** pour activer un bouton. [Commandes d’interaction, Apple](https://support.apple.com/fr-fr/guide/voiceover/cpvokys07/mac).
4. Pour les touches propres à Converse, placer le focus clavier avec Tab ou Maj + Tab, puis relâcher VO. Si VoiceOver intercepte les flèches seules, désactiver la navigation rapide par flèches pendant ce contrôle. [Navigation rapide, Apple](https://support.apple.com/fr-fr/guide/voiceover/vo27943/mac).

## Vérification de la langue

Après une mise à jour, quitter complètement l’application avec Commande + Q puis la rouvrir. Sur un Mac en français, écouter le rôle de « Time » et celui de « Mix lock ». Les noms de paramètres restent en anglais. Les mots français ajoutés par macOS doivent être prononcés avec une voix française. Le mode `--check` indique la langue choisie pour la fenêtre de test, sans contrôler la voix effectivement utilisée.

## Parcours en cinq minutes

| Étape | Action sans souris | Résultat à écouter ou vérifier |
| --- | --- | --- |
| 1. Découverte | Parcourir l’en-tête puis descendre jusqu’à Mode, Time, Feedback et Mix. Revenir avec Maj + Tab. | Le focus est visible. Chaque réglage a un nom, un rôle et une valeur compréhensibles. Mode vaut Tape, Time 375 ms, Feedback 68 %, Mix 35 %. Une seule étape par groupe de choix. |
| 2. Réglage | Sur Time, augmenter puis diminuer la valeur avec les flèches. Essayer aussi Maj + flèche. | Le temps est annoncé en unités physiques. Maj réduit le pas. La parole doit suivre le réglage sans annoncer les autres paramètres. |
| 3. Saisie | Sur Time, Retour, taper `418,5`, Retour. Refaire avec `900`, puis Échap. Enfin saisir `1/8.` et valider. | La voix identifie « Time value ». Le premier résultat s’affiche arrondi à 419 ms. Échap conserve la valeur. Le focus revient à Time. La croche pointée donne 375 ms à 120 BPM. Time sync est coché. Le désactiver avec VO + Espace. |
| 4. Graphe et modes | Sur First repeat, utiliser → puis ↑. Sur Mode, passer de Tape à Digital puis revenir. | → change Time seulement, ↑ change Feedback seulement. Le changement de Mode est annoncé par son nom. |
| 5. Motion | Sur Motion, passer de Off à Pitch avec quatre flèches droites. Parcourir la suite puis revenir à Phaser. | Pitch expose Fine, Semitones et Grain. Rate et Rate sync disparaissent puis reviennent avec Phaser. Aucun arrêt sur un contrôle masqué. |
| 6. Presets | Sur Mix, appuyer sur L. Vérifier Mix lock. Ouvrir Preset browser avec VO + Espace. Parcourir les dix noms puis Load preset et Save preset. Fermer avec Échap. Rouvrir et activer Plain reply. | Le verrou est coché. Aucun contrôle du panneau arrière pendant le choix. Le focus revient au navigateur. Le preset passe à Plain reply et Mix reste à 35 %. |
| 7. Comparaison | Sélectionner Snapshot B, régler Mix à 45 %, faire Commande + Z puis Maj + Commande + Z. Revenir à Snapshot A. | Les états A et B se distinguent à l’oreille. Annuler puis rétablir modifie la valeur. A retrouve sa valeur initiale. |
| 8. Menus et sortie | Activer Zoom and bypass, choisir 125 %, revenir à 100 %. Rouvrir le menu et basculer Bypass deux fois. Dans le navigateur, ouvrir Load preset puis annuler sans charger de fichier. Quitter le groupe avec VO + Maj + ↑. | Les menus, la coche de bypass et la boîte de fichiers sont accessibles. Aucun blocage du focus. Reduction est en lecture seule et reste silencieux au repos. |

## Complément en hôte

Utiliser uniquement un format CNVS-42 ou ultérieur. Une longue liste de paramètres génériques indique que le nouvel éditeur n’est pas chargé. Dans Live ou REAPER, vérifier l’entrée dans le groupe Converse, la saisie de Time, les options de Motion, la sortie du groupe et la réouverture de la fenêtre. Une fois le focus revenu à l’hôte, vérifier que les raccourcis de transport lui reviennent. L’application de test seule ne permet pas de confirmer ce dernier point.

## Retour attendu

Indiquer la version de macOS, l’application ou l’hôte avec son format, puis le numéro de l’étape, la touche utilisée et ce que VoiceOver a dit. Préciser si l’interface a changé sans annonce ou si la commande n’a eu aucun effet.

## Reproduire les vérifications automatiques

```sh
cmake --preset release
cmake --build --preset release --target converse_voiceover converse_plugin_tests
build/release/tests/converse_plugin_tests '[CNVS42]'
"build/release/tests/Converse VoiceOver.app/Contents/MacOS/Converse VoiceOver" --check
```

Le contrôle macOS crée une vraie fenêtre JUCE et interroge ses éléments accessibles. Il vérifie leurs actions, le parcours clavier dans les deux sens et la restitution du focus. Il ne valide pas les annonces vocales.

## Retour et clôture

L’utilisateur a essayé VoiceOver dans la fenêtre dédiée. Après ajout de la langue française à l’application, la voix française lit aussi les libellés anglais. L’utilisateur accepte cette limite et demande la clôture. Les libellés restent en anglais. Le retour ne confirme pas chaque étape du tableau ni le comportement dans les hôtes.
