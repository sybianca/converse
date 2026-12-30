# CNVS-50 — Presets d’usine

Les dix presets ont été écoutés. Au premier tour, dix extraits sur treize ont été retenus, dont les deux sources personnelles. Au second tour, l’utilisateur a préféré B sur les quatre comparaisons. Les trois variantes retenues sont intégrées.

- **Broken counter** réduit le repliement sur la batterie avec Wear à 55 et Drive à 45.
- **Soft crowd** espace les réponses à 640 ms et réduit Wear et Wobble à 15. La variante a été retenue sur la nappe et la phrase.
- **Weather front** place le décalage d’une octave après la boucle pour éviter son accumulation. Feedback descend à 82 et High cut à 4 200 Hz.

Après écoute à sonie égalisée, seuls les gains Output de ces trois variantes ont été recalés, respectivement à −5,7, 0 et −2,7 dB. Les tests de rappel vérifient que chaque preset ramène Effect et Dry du ducking à zéro après modification.

## Mesures avant égalisation des fichiers d’écoute

Le test traite les quatre sources synthétiques du projet avec les dix presets en stéréo à 48 kHz, par blocs de 128 échantillons, à 120 BPM. Il ajoute quatre secondes de silence pour mesurer les répétitions. Chaque source passe une fois à −20 LUFS et une fois avec sa crête à 0 dBFS.

Pour chaque source à −20 LUFS, l’écart est la différence entre les sonies intégrées maximale et minimale des neuf presets hors Runaway clock (Feedback à 104 %). La crête d’échantillon inclut les dix presets aux deux niveaux, soit vingt rendus par ligne.

| Source | Écart | Crête maximale |
| --- | ---: | ---: |
| Phrase | 2,85 LU | −0,56 dBFS |
| Caisse claire | 2,62 LU | −3,10 dBFS |
| Batterie | 2,84 LU | −2,81 dBFS |
| Nappe | 2,89 LU | −1,12 dBFS |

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

Le générateur aligne la sonie des versions directes et traitées pour comparer les timbres et les rythmes. La cible commune de −20 LUFS est abaissée si nécessaire pour respecter le plafond de −1 dBFS. Utiliser le tableau ci-dessus pour juger les écarts de niveau réels.

Basculer entre A et B pendant la lecture. Écouter notamment la retombée de Runaway clock quand le Feedback passe à zéro à 7 s, et le mouvement de hauteur de Second-hand reel lorsque le délai passe de 375 à 600 ms puis revient entre 2 et 6 s. Pour chaque comparaison, choisir **Garder** ou **À revoir**, préciser le moment et le défaut éventuel, puis exporter les retours en texte.
