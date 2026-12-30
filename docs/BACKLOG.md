# Converse : ordre de travail

Les identifiants R renvoient aux [exigences](SPEC.md#exigences-mesurables). Une étape est finie quand ses tests passent, que la sortie réelle est montrée et que l’écoute demandée a eu lieu.

## J0. Conception

- [x] **CNVS-01 Maquette et documents.** Interactions vérifiées par `tools/check-mockup.mjs`, chiffres par `tools/design-checks.mjs`.
- [x] **CNVS-02 Accord** sur les trois [questions ouvertes](SPEC.md#questions-ouvertes) : voix gardée à zéro, Release jusqu’à 3 000 ms, aucun preset d’usine avec ducking.

## J1. Prototypes sonores

Moteur sans JUCE et rendu hors ligne. Aucun travail d’interface avant la fin de J1.

- [x] **CNVS-10 Socle.** CMake, C++20, Catch2 figé, `converse-render` WAV vers WAV, table de paramètres. Sources synthétiques : phrase avec silences, caisse claire, batterie, nappe. Outil de compensation de niveau et page d’écoute à l’aveugle. *Fin : un rendu identique au bit près à l’entrée à Mix 0 (R01), CI macOS, Windows, Linux.* R01 vérifié en local. Dépôt public et CI depuis le 28 décembre 2026.
- [x] **CNVS-11 Ligne et boucle Clean.** Conversions hors boucle, deux têtes, loi de Feedback, filtres, coupe-continu, écrêtage. *Fin : R02, R04 à R07 en Clean. Comparer interpolation cubique et ordre supérieur sur la perte d’aigus en 50 passages.* Lecture à 8 points retenue ([ADR 0001](adr/0001-interpolation-de-la-ligne.md)), écarts de la boucle dans l’[ADR 0002](adr/0002-boucle-clean.md).
  - **Écoute du 28 décembre 2026, à l’aveugle et à niveau égal : favorable.** Usure sur la phrase 5/5 (Wear 55, Drive 60, et les deux poussés). Caisse claire : Feedback 90 et 110 à 5/5, 97 à 3/5, 104 à 2/5 (« trop linéaire »). Batterie de 3 à 5/5. Nappe : Wobble 100 et mouvement de Time à 5/5, Wobble 35 à 4/5. Valeurs de Clean gardées.
  - Phrase neutre à 3/5, « un peu trop sourd » : la répétition a le même spectre que la source, c’est la source qui est sombre (0,014 % de l’énergie au-dessus de 4 kHz). Phrase brillante ajoutée en CNVS-12.
- [x] **CNVS-12 Boucle usée des cinq modes.** Drive, Wear et Wobble propres à chacun. *Fin : R03, R05, R06, R11 à R13, R23, R28. WAV des répétitions 1 et 5 à niveau égal, 15 rendus (cinq modes, trois sources). **Écoute : chaque mode se reconnaît-il, et la cinquième est-elle un son nouveau ?** Une traduction inaudible est remplacée, avec un ADR.* Valeurs et écarts dans l’[ADR 0003](adr/0003-modes-uses.md). R04 et R07 tiennent déjà dans les cinq modes, à 375 ms. Phrase brillante ajoutée (`pluck`).
  - **Écoute du 28 décembre 2026, à l’aveugle et à niveau égal : favorable**, « caractère bien diversifié ». Notes de 3 à 5/5. Voix à zéro : Digital et Tape 5/5, les autres 4/5. Réglages d’ouverture : Clean et Digital 5/5. Poussé : Tape et Bucket 5/5, aucun jugé excessif.
  - **Bucket** « sourd » ou « étouffé » dans trois groupes (3/5 en phrase brillante) : filtre à 2,3 kHz à Wear 55. Avec 1 500 Hz et 450 Hz à Wear 100, il passe à 3 kHz et R03 tient encore (3,02 dB).
  - **Tape** « un peu désaccordé ? » (3/5 en phrase brillante), « tremolo » sur la nappe : à Wobble 35, la hauteur s’écarte de ±9 cents à la première répétition et de −47 à +27 à la cinquième.
  - **Diffuse** : « attaque mangée, pas désagréable », « phasing très marqué » sur la nappe (4/5).
- [x] **CNVS-13 Mouvement de Time.** Fondu, glissement, inertie, paliers. *Fin : R09, et R08 pour Time. **Écoute sur nappe : lent, rapide, aller et retour, automation continue.*** Vitesses réduites et ajustement de Bucket dans l’[ADR 0004](adr/0004-mouvement-de-time.md).
  - **Écoute du 28 décembre 2026, à l’aveugle et à niveau égal.** Clean et Diffuse : 4 et 5/5 dans tous les gestes (« shimmer » en Clean sur le geste lent, sans note).
  - **Avant et après** : le nouveau Bucket est préféré deux fois sur trois et reste ; l’ancien Tape trois fois sur trois et revient.
  - **Bucket** « cranté » sur le geste lent (2/5) : départ adouci, puis retiré. À la réécoute, « difficile à dire » : l’original est préféré sur le geste lent (5/5 contre 3/5), l’essai sur l’ondulation (5/5 contre 4/5, « rien de certain »).
  - **Digital** « sifflement aliasé » (2/5 sur le saut, 5/5 sur l’aller et retour) : le sifflement, vers 10,6 kHz, est présent avant tout mouvement de Time. C’est le repliement du mode. **Décidé : gardé tel quel.**
  - **Ondulation continue** : Clean 5/5, Digital et Tape 2/5. Geste extrême, laissé tel quel.
- [x] **CNVS-14 Motion, Loop contre Post.** Quatre effets, deux positions. *Fin : R07 avec résonance et Feedback au maximum, R14. **Écoute : huit paires Loop et Post à niveau égal.** Dire si un chorus manque vraiment.* Détails dans l’[ADR 0005](adr/0005-motion.md). R14 est jugé en Clean, un cycle par répétition : **accepté**. Charge au pire : 4,4 % d’un cœur, à surveiller pour R24.
  - **Écoute du 28 décembre 2026, à l’aveugle et à niveau égal.** Aucun extrait sous 3/5. Post est préféré pour Phaser et Filter (5/5 contre 3 ou 4) et pour Pitch +12 (5/5, « très beau », contre 3/5, « un peu trop »). Loop est préféré pour Shift (5/5, « encore meilleur », « belle texture »). Pitch −5 : « très difficile à départager ».
  - **Filter en Loop** « un peu court » sur la nappe : à Resonance 45, la division par la résonance retire 10 dB par passage sous la coupure, en plus de Feedback. **Décidé : 20 % par défaut**, soit 3,4 dB par passage. La course ne change pas.
  - Aucun chorus réclamé dans les notes ; la question reste ouverte.
- [x] **CNVS-15 Emballement.** Caisse claire, Feedback de 90 à 110 % puis 0. *Fin : R04 dans tous les modes. Reprendre la remarque de CNVS-11 : à 104 %, Clean monte puis se fige. **Écoute : l’approche des 100 % est-elle jouable ?** Sinon revoir les segments de la loi. Vérifier Shift et Pitch au-delà de 100 %.* Mesures dans l’[ADR 0006](adr/0006-emballement.md). **Tape s’entretient dès 102 % à l’ouverture, au lieu de 109 % : version d’essai retenue par l’utilisateur le 28 décembre 2026.**
  - **Écoute du 28 décembre 2026, à l’aveugle et à niveau égal : trop sage. J1 n’est pas accepté.** Diffuse 5/5 dans les trois groupes de modes (« bouillonnant », « fun », avec un doute sur sa tenue dans un mix). Bucket 4/5 partout, mais « il en manque encore » à 110. Clean 3 à 4/5 (« à peine assez » à 110). Digital 3 à 4/5 (« étouffé », « sourd »). Tape 3/5, puis **2/5 à 110 : « trop sourd pour être utile »**. Clean à 104 : trop régulier, avec ou sans Wobble. Pitch +1 et Shift −120 à 5/5, Shift +35 à 3/5, **Pitch −12 à 1/5 (« quasi que du silence »)**.
  - **Mesure : la montée est trop lente.** 110 % ajoute au plus 0,83 dB par passage, moins ce que l’usure retire. Aux réglages d’ouverture, en 11 s à 110 %, le niveau ne gagne que 6 à 11 dB, sans atteindre l’écrêtage. En tournant de 90 à 110 %, aucun mode sauf Diffuse ne retrouve à 11 s son niveau de départ.
  - **Mesure : Tape et Digital s’enferment dans le grave**, vers 190 et 200 Hz en quelques secondes ; Bucket monte vers 1 100 Hz.
  - **Défaut : Pitch −12 en Loop remplit la boucle vers 17 Hz**, sous l’audible. Corrigé ci-dessous.
  - **Seconde écoute, à l’aveugle, sur les sons de l’utilisateur : tout est gardé** (Feedback jusqu’à 125 %, Tape et Digital éclaircis au-dessus de 104 %, Pitch −12 audible). L’essai est préféré dans 7 paires sur 11, l’actuel dans 2, 2 égalités. Tape sur un coup : 5/5 contre 3 (« nettement »). Digital sur charleys : 5/5 contre 3 (« trippy »). Bucket sur basse : 5/5 (« bien sale »).
  - Réserves : Clean sur voix, 4/5 contre 5 pour l’ancien. Pitch −12, « vraiment cool » mais plus confus dans le grave. Diffuse dans un mix à 125 % : 3/5, « pas lisible mais fun », contre 5/5 à 110 %.
  - **À reprendre : Diffuse sur un synthé tenu « sonne faux »** (2/5, puis 4/5). La boucle ne désaccorde pas : 10 cents au plus au huitième passage à Wobble 35, moins que Digital (37) et Tape (26). Ce synthé enchaîne trois accords qui se heurtent au demi-ton, et un écho long les superpose. **Écoute des cinq modes : Diffuse n’est pas en cause** (5/5, comme Digital ; Clean et Bucket 4/5, Tape 3/5, « un poil trop dissonant »). Dans Diffuse, Wobble 0 est préféré à 35 (5/5 contre 3) et à un écho plus court (4/5, « manque d’écho »). Aucun changement de son ; pour les dix réglages, essayer un Wobble faible sur les accords tenus.
  - **Digital sous 104 %** perdait jusqu’à 7,5 dB par passage vers 2 kHz, par annulation entre deux filtres. Essai, [ADR 0003](adr/0003-modes-uses.md) : préféré dans 3 paires sur 6 (basse, synthé, voix), l’actuel dans 2 (batterie, « du détail », « de très peu »), 1 égalité (piano, 5/5, « je perçois de l’aliasing mais j’aime bien »). **Gardé.**

**J1 clos le 28 décembre 2026.** Écoutes acceptées par l’utilisateur. CI du commit `81eae9f` : Linux et Windows réussis ; macOS en attente d’une machine chez GitHub, jamais exécuté à ce jour. Les mêmes tests passent sur le Mac de développement.

## J2. Moteur complet

- [x] **CNVS-20 Stéréo.** Straight, Wide, Ping-pong, Width. *Fin : R15 et écoute en mono. Choisir le décalage de Wide.* Détails dans l’[ADR 0007](adr/0007-stereo.md).
  - Straight identique au bit près. R15 tenu, R04, R07, R20, R21 et la stabilité revérifiés en Wide et en Ping-pong.
  - **Seuil de R15 en Wide révisé avec l’accord de l’utilisateur, le 29 décembre 2026** : 3,5 LU de perte au plus en moyenne et 6 au pire (mesuré : 3,29 et 5,81), au lieu de 3 au plus, tenu à aucun décalage de 1 à 30 ms.
  - Écoute au casque : de 6 à 25 ms, « impossible à distinguer », « tous très larges ». **11 ms gardé.** En mono, le recul de l’écho n’est pas gênant.
  - Sans retour d’écoute : Ping-pong, Width et Motion en Wide. À réécouter avec les transitions (CNVS-22).
- [x] **CNVS-21 Ducking.** Reprise de `Ducker.h`. *Fin : R16 à R19. Écoute du dialogue en Input sur phrases à 120, 90, 60 et 40 BPM, Release de 150 à 3 000 ms.*
  - `Ducker.h` repris de Confine, espace de noms excepté. La référence des tests est la copie à l’octet près du commit `1b2580a`, dans `tests/engine/confine/`.
  - R16 à R19 tenus. À 0 %, 605 rendus identiques à l’octet près à ceux d’avant, dans les trois réglages de Stereo.
  - Charge à 192 kHz : 0,1 à 0,2 point de plus, 4,9 % au pire pour 5 % permis. **Presque plus de marge pour les transitions** (CNVS-22) : à alléger.
  - Écoute à l’aveugle du 29 décembre 2026 (`tools/render-samples.mjs dialogue`), sur des phrases découpées dans les sons de l’utilisateur : « le dialogue marche globalement ». Notes sur 5 :

    | Release | 120 BPM | 90 | 60 | 40 |
    | --- | --- | --- | --- | --- |
    | 150 ms, défaut | 3 | 3 | 4 | 4 |
    | 1 000 ms | 3 | 5 | 4 | 5 |
    | 3 000 ms | 5 | 5 | 5 | 5 |

  - La course prolongée à 3 000 ms se justifie donc, même à 120 BPM. Le défaut de 150 ms, décidé, n’a pas changé.
  - Réserve de l’utilisateur : les phrases ne suivaient pas le tempo d’origine des sons, ce qui a compliqué l’écoute. **Prochaines écoutes au tempo de chaque son**, ou à sa moitié. Side-chain mesuré, pas écouté.
- [x] **CNVS-22 Transitions.** Modes, Motion, Loop et Post, Stereo. *Fin : R08 sur tous les réglages, R10.*
  - Préalable fait : moteur allégé, son identique au bit près sur Mac arm64 (705 rendus et 3 200 sessions aléatoires comparés à l’ancien moteur). Rien n’est approché : ce qui ne bouge pas n’est plus recalculé, et les deux voies de Shift avancent ensemble.
  - Charge à 192 kHz, 75 cas (`converse-load`), ancien et nouveau moteur mesurés tour à tour : 4,96 % au pire avant, 4,22 % après. Gain de 6 à 24 % selon le cas.
  - Fondu entre deux chaînes, compensation de Drive qui suit la ligne, diffuseurs toujours prêts, Pitch au retour de Wide : [ADR 0008](adr/0008-transitions.md).
  - R10 tenu. R08 tenu sur les 33 réglages, avec une réserve : Drive de 0 à 100 % d’un coup, en Tape, dépasse de 0,3 dB. **Accepté.**
  - Charge avec quatre changements de mode par seconde : 4,65 % au pire. En rafale sans répit : 6,1 %, à reprendre en CNVS-25.
  - Écoute à l’aveugle (`tools/render-samples.mjs transitions`) : 4 ou 5 sur 5 partout avec le nouveau moteur. Drive passe de 3 à 5. Ping-pong et Width écoutés ; Motion en Wide ne l’est toujours pas.
- [x] **CNVS-23 Tempo.** *Fin : règles de SPEC à 40, 120, 400 BPM, sans tempo, tempo perdu en lecture.*
  - Première répétition sur l’échantillon attendu pour les 21 notes. Deux défauts corrigés : Time glissait depuis 120 BPM au premier bloc, et un tempo perdu tout près de 120 BPM n’y revenait pas exactement : [ADR 0009](adr/0009-tempo.md).
  - Réglages tenus : 605 rendus identiques à l’octet près. Pas d’écoute : rien ne change une fois le son lancé. À vérifier en hôte avec le plugin.
- [x] **CNVS-24 Robustesse.** *Fin : R20 à R22, R25, de 44,1 à 192 kHz et de 1 à 2 048 échantillons. Valeurs non finies, dénormaux, réglages aléatoires pendant 10 min.*
  - Tout passe, mesures dans l’[ADR 0010](adr/0010-robustesse.md). Un défaut corrigé : Digital prenait une garde, donc un verrou possible, à son premier passage.
  - R25 est désormais surveillé dans tous les programmes de test.
  - R22 précisé dans SPEC avec l’accord de l’utilisateur : à Wobble 0, contre un moteur dont l’ancien écho s’est éteint. 0,08 LU au plus pour 0,5.
- [x] **CNVS-25 Charge et veille.** *Fin : R24, pire bloc pendant une rafale de modes publié à part.*
  - R24 : 4,56 % au pire à 192 kHz, quatre changements de mode par seconde compris. Au repos : 0,14 %, contre 3 à 4 % avant.
  - Pire bloc en rafale de modes : 7,6 % de sa durée (192 kHz, blocs de 32). Détails dans l’[ADR 0011](adr/0011-charge-et-veille.md).

## J3. Plugin

- [x] **CNVS-30 Trois formats.** Bus auxiliaire mono et stéréo, identité, bypass séparé en CLAP. *Fin : auval, pluginval 5 puis 10, clap-validator.*
  - macOS arm64, Release : auval réussi, pluginval réussi aux niveaux 5 et 10 sur le VST3, clap-validator 34 réussis, 10 ignorés, aucun échec ni avertissement.
  - Les quatre combinaisons mono et stéréo des bus principal et auxiliaire sont vérifiées dans le binaire CLAP.
- [x] **CNVS-31 État, presets, A/B, Undo, verrou de Mix.** *Fin : R26, dix réglages d’écoute chargés à l’identique.*
  - R26 sur macOS arm64, Release : rappel des valeurs et rendu identique à 48 kHz sur les binaires AU et VST3 (2 s) et CLAP (1 s). États abîmés rejetés sans modifier les réglages. Vérification complémentaire de 100 sessions aléatoires sur le processeur.
  - Dix noms et 330 valeurs confrontés à la maquette. Presets utilisateur en `.converse`, deux historiques de 100 gestes, B initialisé à partir de A. Commandes dans le bandeau de l’éditeur générique.
  - auval et pluginval 5 puis 10 réussis. clap-validator : 34 réussis, 10 ignorés, aucun échec ni avertissement.
- [x] **CNVS-32 Premier essai en hôte**, interface générique. *Fin : retour de l’utilisateur dans Live (AU, VST3) et Reaper (AU, VST3, CLAP) : side-chain, bypass, réouverture, latence.*
  - J3 clos. L’utilisateur a validé les 20 contrôles sur les cinq combinaisons prévues. [Protocole et résultats](CNVS-32-retours.md).

## J4. Interface

- [x] **CNVS-40 Fenêtre et contrôles.** *Fin : R27, tests de gestes repris de la maquette, virgule décimale.*
  - [Rendu natif, captures R27 et contrôles manuels](CNVS-40-interface.md).
- [x] **CNVS-41 La conversation.** Même estimation du gain de boucle que le moteur. *Fin : comparaison avec les captures, cinq modes reconnus par une personne qui ne lit pas leur nom, 30 images par seconde sans charge du thread audio.*
  - [Calcul, comparaison et planche anonyme](CNVS-41-graphe.md). Deux essais humains à 3/5. Bucket et Diffuse intervertis dans les deux cas. Critère de reconnaissance immédiate non atteint, écart accepté par l’utilisateur.
- [x] **CNVS-42 Accessibilité.** *Fin : parcours complet au clavier, VoiceOver essayé par l’utilisateur.*
  - Parcours clavier et contrôles natifs implémentés. [Essai VoiceOver](CNVS-42-VoiceOver.md) effectué. Prononciation mixte acceptée par l’utilisateur.

## J5. Presets et diffusion

- [x] **CNVS-50 Presets d’usine.** *Fin : Effect et Dry à 0 dans tous (test), écoute des dix réglages, sonie à 3 LU près hors emballement, aucun dépassement de 0 dBFS.*
  - [Mesures et séance d’écoute](CNVS-50-presets.md) · 80 rendus conformes, écart maximal de 2,89 LU hors emballement. Dix presets validés après deux tours d’écoute.
- [x] **CNVS-51 Recette finale** dans Live et REAPER sur macOS arm64. *Fin : matrice prévu, compilé, validé, remplie dans ARCHITECTURE.md.*
  - [Protocole et tableau de retour](CNVS-51-recette.md) · cinq combinaisons validées en arm64, essais Intel en hôte reportés à la demande de l’utilisateur.

## Essais demandés et étapes

| Essai | Exigences | Étape |
| --- | --- | --- |
| Première et cinquième répétitions à niveau égal | R03 | CNVS-12 |
| Écoute en mono | R15 | CNVS-20 |
| Feedback maximal puis silence | R04, R05 | CNVS-11, 15 |
| Automation rapide de Time | R08, R09 | CNVS-13 |
| Changements de mode en rafale | R10 | CNVS-22 |
| 44,1 à 192 kHz | R02, R11, R13 | CNVS-12, 24 |
| Blocs de 1 à 2 048 échantillons | R20 | CNVS-24 |
| Parité du ducking | R16, R17 | CNVS-21 |

## Risques

| Risque | Signe | Réponse |
| --- | --- | --- |
| Les modes se ressemblent à niveau égal | CNVS-12 : confusion à l’écoute | Revoir la chaîne avant tout le reste |
| Repliement trop fort au facteur 2 | R12 dépasse −60 dBc | Saturation à primitive, puis facteur 4 (D augmente) |
| Fondus de Time en crans | CNVS-13, automation lente en Clean | Glissement très lent et imperceptible pour les petits écarts |
| Diffuse devient une réverbération | R23 échoue ou l’écoute le dit | Réduire la somme des passe-tout |
| Orange sans auto-oscillation, avec Shift ou Pitch | CNVS-15 | Affiner l’estimation ou le texte de la fenêtre |

## Après la V1

Ce que l’architecture doit permettre dès maintenant pour ne pas casser les sessions. Tout ajout prend un nouvel identifiant et un `versionHint` supérieur, avec un défaut qui laisse le son identique au bit près.

| Ajout | À prévoir en V1 |
| --- | --- |
| Deux lignes indépendantes | La ligne est une classe, instanciée par voie. `time` et `feedback` restent ceux de la première. Le croisement stéréo est une matrice |
| Motifs rythmiques, accentuation | Les têtes de sortie sont une liste d’une seule tête, avec position et gain. Un motif ajoute des têtes sans toucher à la boucle |
| Éditeur de séquence | L’état XML accepte des éléments inconnus à côté des `PARAM` et les conserve |
| Lecture à l’envers | La position de lecture est une trajectoire quelconque, pas un simple retard fixe. Prévoir le double de la mémoire de Time |
| Gel | L’écriture dans la ligne peut être suspendue par une rampe. Pendant le gel, la chaîne du mode et le coupe-continu devront être contournés, sinon ils usent la boucle |
