# Converse

Écho créatif en AU, VST3 et CLAP, quatrième plugin de la famille Confine, Contort, Convect. Le son dialogue avec ses répétitions, qui s’abîment à chaque passage. Priorité à macOS arm64.

## Sources de vérité, dans cet ordre
1. docs/SPEC.md : comportement, paramètres, seuils mesurables
2. docs/ui/mockup.html : dimensions, couleurs, textes et états de l’interface
3. docs/ARCHITECTURE.md : contenu de la boucle, stabilité, latence
4. docs/BACKLOG.md : ordre de travail et critères de fin
Si deux sources se contredisent, ou si une exigence est infaisable, arrête-toi et dis-le. Ne tranche pas en silence.

## État
Conception terminée. Jalon J1 clos : moteur à cinq modes, mouvement de Time, Motion, emballement jusqu’à 125 % et outils hors ligne, écoutes acceptées. CNVS-20, stéréo, close. CNVS-21, ducking, clos. CNVS-22, transitions, close ; charge 4,65 % au pire avec quatre changements de mode par seconde, pour 5 %. CNVS-23, tempo, close. CNVS-24, robustesse, close. CNVS-25, charge et veille, close : 4,56 % au pire, 0,14 % au repos. CNVS-30 close sur macOS arm64, AU, VST3 et CLAP avec éditeur générique. CNVS-31 close, rappel des sessions vérifié sur les trois formats, dix presets, A/B, Undo et verrou de Mix. CNVS-32 et J3 clos, 20 contrôles validés par l’utilisateur dans Live et REAPER. CNVS-40 clos, fenêtre JUCE et contrôles natifs. Voir docs/CNVS-40-interface.md pour les captures et vérifications manuelles. CNVS-41 clos avec une limite de reconnaissance acceptée par l’utilisateur (docs/CNVS-41-graphe.md). CNVS-42 clos après essai VoiceOver, prononciation mixte acceptée (docs/CNVS-42-VoiceOver.md). CNVS-50 clos après deux tours d’écoute (docs/CNVS-50-presets.md). CNVS-51 en cours, trois formats universels installés, recette Live et REAPER en attente (docs/CNVS-51-recette.md). Les prototypes sonores passent avant l’interface.

## Famille
Confine, Contort et Convect sont en lecture seule. Aucun chemin vers eux dans la compilation. Le code repris est copié avec sa notice et sa révision. Pour le ducking, le code de Confine fait foi, pas sa maquette. Seul écart accepté : Release va jusqu’à 3 000 ms.

## Architecture
engine/  moteur C++20, aucune dépendance à JUCE
plugin/  AudioProcessor, paramètres, état, presets
ui/      composants JUCE, textes dans un seul fichier
tests/   moteur et plugin (Catch2)
tools/   rendu WAV hors ligne, vérification de la maquette et des calculs
libs/    sous-modules figés
docs/adr/  une page par décision qui s’écarte des documents

## Règles de la boucle
- Toute dégradation est dans la boucle, avant l’écriture dans la ligne.
- Chaque étage a un gain maximal de 1 à petit signal. Aucun mode ne s’entretient sous 100 % de Feedback ; 100 % est la limite exacte sans usure. Seule exception au gain de 1, acceptée : le plancher de Pitch, au-dessus de 100 % de Feedback.
- Une dégradation voulue se commande, disparaît à zéro et ne dépend pas de la fréquence d’échantillonnage. Tout le reste est un défaut.
- Chaque mode garde sa voix à Drive, Wear et Wobble nuls : Bucket sombre, Digital granuleux. Clean seul est neutre.
- Quantification par troncature vers zéro, jamais par arrondi. Aucun souffle sans signal. Tirages à graine fixe.
- Le direct n’est jamais converti, filtré ni saturé. Latence déclarée : 0.
- La réduction du ducking n’entre jamais dans la boucle. Aucun preset d’usine ne l’active.

## Thread audio : interdits absolus
- allocation, libération, verrou, entrée-sortie, journalisation, exception
- toute opération dont la durée dépend d’un autre thread
Toute la mémoire est réservée dans prepare(). L’interface lit et écrit par atomiques ou par file sans verrou.

## Règles de code
- Les identifiants de paramètres de SPEC.md sont définitifs dès la première version diffusée.
- Tout réglage continu est lissé. Dénormaux et valeurs non finies traités à l’entrée.
- Aucune constante audio sans nom ni unité : kFadeMs, pas 50.
- Potentiomètres au glissement vertical. La saisie accepte la virgule décimale.
- Aucune dépendance nouvelle sans accord. Zéro avertissement dans engine/, plugin/ et ui/.

## Langue
Documents en français. Interface, code, commentaires, commits et README en anglais.

## Originalité et dépôt
- Replika est une référence d’écoute. Ne reprends ni nom, ni apparence, ni texte, ni preset. N’analyse pas son binaire.
- Licence AGPL-3.0-only, en-tête SPDX dans chaque fichier source, THIRD_PARTY.md à jour.
- Aucun secret, chemin personnel ni audio sans droits dans un commit. Aucun push sans demande.

## Ce que tu ne peux pas juger
Tu n’entends pas le son. N’écris jamais qu’un rendu « sonne bien ». Fournis des mesures et des WAV à niveau compensé dans build/renders/, puis demande une écoute. Phrases, batteries et nappes pour l’écoute ; impulsions pour la mesure seulement. Un essai en hôte n’est réussi que si l’utilisateur le dit.

## Terminé veut dire
1. chaque critère est couvert par un test, ou listé comme vérification manuelle
2. les tests passent, et tu montres la sortie réelle
3. auval, pluginval et clap-validator passent si plugin/ ou ui/ a changé
4. l’étape est cochée dans docs/BACKLOG.md
5. un commit par étape, préfixé par son identifiant
Un test qui échoue se corrige dans le code. Ne relâche jamais un seuil sans accord.

## Vérifier la maquette
Trois parties indépendantes, à lancer en parallèle :
    node tools/check-mockup.mjs controls
    node tools/check-mockup.mjs ducking
    node tools/check-mockup.mjs captures
Les chiffres de conception : node tools/design-checks.mjs

## Compiler et tester
Pendant une itération, reconstruire uniquement les cibles concernées et exécuter les cas touchés. Exemple pour le retour au tempo par défaut après configuration du preset release :

    cmake --build --preset release --target converse_sync_tests
    build/release/tests/converse_sync_tests "A lost tempo goes back to exactly 120 BPM"

Sans filtre, le binaire joue tout le module. Vérifier que le filtre a sélectionné des tests. Pour un changement partagé, couvrir les modules consommateurs. Les tags Catch2 se passent au binaire, tandis que `ctest -R` filtre les noms de tests.

Avant de clore une étape, lancer la suite complète sur le code intégré et les validations applicables de « Terminé veut dire ». Ne pas relancer une suite déjà réussie sur les mêmes sources et la même configuration.

    cmake --preset release && cmake --build --preset release && ctest --preset release
    node tools/render-listening.mjs     # build/renders/cnvs-15/index.html
    build/release/tools/converse-load   # charge, R24
Les écoutes se font de préférence sur les sons de l’utilisateur, dans samples/, hors de Git (tools/render-samples.mjs), au tempo de chaque son ou à sa moitié.
