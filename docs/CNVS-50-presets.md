# CNVS-50 — Presets d’usine

Seul le gain Output a changé sur huit des dix presets. Second-hand reel, le réglage initial, conserve son niveau. Les tests de rappel vérifient que chaque preset ramène Effect et Dry du ducking à zéro après modification.

## Mesures avant égalisation des fichiers d’écoute

Le test traite les quatre sources synthétiques du projet avec les dix presets en stéréo à 48 kHz, par blocs de 128 échantillons, à 120 BPM. Il ajoute quatre secondes de silence pour mesurer les répétitions. Chaque source passe une fois à −20 LUFS et une fois avec sa crête à 0 dBFS.

Pour chaque source à −20 LUFS, l’écart est la différence entre les sonies intégrées maximale et minimale des neuf presets hors Runaway clock (Feedback à 104 %). La crête d’échantillon inclut les dix presets aux deux niveaux, soit vingt rendus par ligne.

| Source | Écart | Crête maximale |
| --- | ---: | ---: |
| Phrase | 2,72 LU | −0,21 dBFS |
| Caisse claire | 2,62 LU | −3,10 dBFS |
| Batterie | 2,75 LU | −1,50 dBFS |
| Nappe | 2,89 LU | −1,52 dBFS |

Ces mesures portent sur ce corpus et cette durée. Elles ne garantissent pas la marge sur toute entrée, en particulier lors d’un emballement prolongé.

## Reproduire et écouter

Depuis la racine du dépôt configuré en Release, lancer les commandes suivantes.

```sh
cmake --build --preset release
build/release/tests/converse_factory_levels
build/release/tests/converse_plugin_tests '[factory]'
node tools/render-factory.mjs
```

Ouvrir `build/renders/cnvs-50/index.html` dans le navigateur. Les onze comparaisons couvrent les dix presets, dont Soft crowd sur deux sources. Sur le Mac de travail, utiliser `node tools/render-factory.mjs --samples` pour ajouter les deux extraits privés de synthé et de batterie. Garder les rendus locaux.

Le générateur aligne la sonie des versions directes et traitées pour comparer les timbres et les rythmes. Le plafond de −1 dBFS ramène la cible commune des 26 fichiers à −24,43 LUFS pour cette séance. Utiliser le tableau ci-dessus pour juger les écarts de niveau réels.

Basculer entre A et B pendant la lecture. Écouter notamment la retombée de Runaway clock quand le Feedback passe à zéro à 7 s, et le mouvement de hauteur de Second-hand reel lorsque le délai passe de 375 à 600 ms puis revient entre 2 et 6 s. Pour chaque comparaison, choisir **Garder** ou **À revoir**, préciser le moment et le défaut éventuel, puis exporter les retours en texte. La clôture attend cette écoute.
