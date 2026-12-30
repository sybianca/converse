# Converse : architecture proposée

Document de conception du 28 décembre 2026. Aucun son n’a encore été produit. Chaque choix porte un statut :

- **Acquis** : fixé par le cahier des charges ou par le code de la famille.
- **Calculé** : vérifié sur un petit modèle, par `node tools/design-checks.mjs`. Le modèle n’est pas le moteur.
- **À écouter** : hypothèse que seul un prototype sonore peut trancher.

Le comportement et les seuils sont dans [SPEC.md](SPEC.md), l’ordre de travail dans [BACKLOG.md](BACKLOG.md).

## Idée directrice

Une seule ligne à retard par voie, commune aux cinq modes. Un mode se résume à deux choses : **ce qui abîme le son avant son écriture dans la ligne**, et **la façon dont la tête de lecture se déplace**. Changer de mode ne vide donc jamais l’écho : le contenu de la ligne reste, et le mode suivant continue de l’abîmer.

```mermaid
flowchart LR
  IN["Entrée"] --> UP["Conversion ↑"]
  UP --> SUM(("+"))
  SUM --> CUT["Low cut<br/>High cut"]
  CUT --> DEG["Chaîne du mode<br/>Drive, Wear, souffle"]
  DEG --> ML["Motion<br/>si Loop"]
  ML --> SAFE["Coupe-continu 5 Hz<br/>écrêtage doux"]
  SAFE --> LINE["Ligne à retard"]
  LINE -- "tête de boucle, à Time" --> FB["Feedback<br/>croisement stéréo"]
  FB --> SUM
  LINE -- "tête de sortie, à Time − D" --> MP["Motion<br/>si Post"]
  MP --> DOWN["Conversion ↓"]
  DOWN --> W["Width"]
  W --> DE["Réduction Effect"]
  DE --> MIX["Mix"]
  IN -- "son direct, jamais converti" --> DD["Réduction Dry"]
  DD --> MIX
  MIX --> OUT["Output"]
  IN -. "Input" .-> DET["Détecteur"]
  SC["Bus auxiliaire"] -. "Sidechain" .-> DET
  DET -.-> DE
  DET -.-> DD
```

La dégradation précède l’écriture. La première répétition est donc passée une fois dans la chaîne, la cinquième cinq fois.

## Contenu exact de la boucle

Ordre commun, à chaque passage : somme de l’entrée et du retour, Low cut, High cut, chaîne du mode, Motion si Loop, coupe-continu, écrêtage doux, écriture. Le retour applique Feedback et le croisement stéréo.

| Mode | Chaîne avant l’écriture, dans l’ordre | Wobble | Quand Time bouge |
| --- | --- | --- | --- |
| **Clean** | Saturation douce symétrique, puis passe-haut et passe-bas à un pôle selon Wear | Dérive sinusoïdale lente de la tête, 0,15 Hz | Fondu de 50 ms entre deux têtes |
| **Bucket** | Compression 2:1, écrêtage asymétrique du circuit, expansion 1:2, passe-bas d’ordre 4 lié à l’horloge, souffle | Oscillation régulière de la tête, 0,8 Hz | Glissement, constante de 16 ms, vitesse bornée |
| **Tape** | Saturation de bande avec préaccentuation, perte de tête (passe-bas d’ordre 2) et bosse grave, souffle, pertes de niveau brèves | Pleurage (0,5 à 2 Hz) et scintillement (6 à 12 Hz) par bruits filtrés | Glissement du second ordre, 90 % du chemin en 400 ms |
| **Digital** | Écrêtage du convertisseur, passe-bas d’entrée volontairement incomplet, échantillonnage à horloge fixe en Hz (32 kHz à Wear 0), troncature compandée (12 bits à Wear 0) | Gigue par paliers de l’horloge de lecture | Vitesse de lecture tenue par paliers de 40 ms |
| **Diffuse** | Saturation, puis quatre passe-tout de Schroeder par voie (0,7 à 40 ms selon Wear) | Longueur des passe-tout, en quadrature | Fondu de 50 ms entre deux têtes |

Statut : **à écouter**, valeurs comprises. Réalisé en CNVS-12, valeurs et écarts dans l’[ADR 0003](adr/0003-modes-uses.md). Mouvement de Time réalisé en CNVS-13, [ADR 0004](adr/0004-mouvement-de-time.md).

### Traductions modifiées par rapport au cahier des charges

- **Bucket, Wear.** Le souffle suit la puissance du son, à −34 dB au plus : il respire et s’éteint avec lui. L’injecter entre compression et expansion rendait la boucle instable ([ADR 0003](adr/0003-modes-uses.md)).
- **Digital, Wobble.** Moduler seulement l’horloge d’échantillonnage change le repliement mais laisse la hauteur stable. À faible Wear l’écart serait inaudible. La gigue agit donc aussi sur la lecture.
- **Diffuse, Wear.** À 0, l’étage est court-circuité : Diffuse devient presque Clean, à son adoucissement près. Les autres modes gardent une [voix](SPEC.md#la-voix-de-chaque-mode) plus marquée.

### Ce que Diffuse s’interdit

Pour rester un écho, l’étage garde l’attaque : la première sortie des passe-tout est immédiate, et leur somme ne dépasse pas 6 % de Time, valeur mesurée par R23 ([ADR 0003](adr/0003-modes-uses.md)). Au-delà, on entre chez Confine.

## Motion : Loop et Post

Deux exemplaires de l’effet sont réservés à la préparation, un par position. Un seul est entendu.

| | Loop | Post |
| --- | --- | --- |
| Place | Après la chaîne du mode, avant le coupe-continu | Après la tête de sortie, avant Width |
| Répétition *k* | Transformée *k* fois | Transformée une fois |
| Compte dans la stabilité | Oui | Non |
| Retard propre du Pitch | Déduit des deux têtes | Déduit de la tête de sortie |

Passer de l’un à l’autre est un fondu de 50 ms. En Loop, le contenu déjà écrit garde ses transformations.

- **Phaser** : six passe-tout du premier ordre, moyenne avec le signal non déphasé. Gain maximal de 1.
- **Filter** : filtre à variables d’état, intégration trapézoïdale. **La sortie est divisée par sa résonance**, donc son gain maximal vaut 1.
- **Shift** : décalage de fréquence à bande latérale unique, par paire de passe-tout récursifs. Pas de retard fixe, mais une dispersion dans le grave à mesurer.
- **Pitch** : deux têtes glissantes et fondu entre grains. Son retard moyen vaut la moitié du grain à l’octave.

Réalisé en CNVS-14, valeurs et ajouts dans l’[ADR 0005](adr/0005-motion.md).

## Stabilité

**Règle : tous les étages de la boucle ont un gain maximal de 1 à petit signal.** Sous 100 %, aucun mode ne s’entretient, à aucun réglage. 100 % est la limite exacte sans usure ; Wear la repousse un peu : 102 % en Tape à l’ouverture. Les filtres de Tape rendent ce qu’ils retirent à leur meilleure fréquence ([ADR 0006](adr/0006-emballement.md)). Au-delà, l’écrêtage borne l’énergie. **Seule exception, au-dessus de 100 % :** le plancher de Pitch, qui ajoute le grave non transposé au son transposé et peut dépasser 1.

| Risque | Réponse | Preuve actuelle |
| --- | --- | --- |
| Pic de résonance à fort Feedback | Filtre normalisé par son maximum, puis coude à 0,5 et plafond à 1 (`softClip` de Confine) | Calculé : passe-bas Q 20 à 125 %, la boucle reçoit au plus +2,7 dBFS avant l’écrêtage, contre +30,3 dBFS sans normalisation |
| Saturation qui ajoute du gain | Pente de 1 à l’origine et courbe concave, compensation de niveau hors boucle | Mesuré en Clean |
| Cycle limite de la quantification | Troncature vers zéro de la valeur compandée, jamais d’arrondi | Calculé : à 97 % et 12 bits, l’arrondi laisse un résidu à −42 dBFS pour toujours, la troncature atteint zéro exact en 131 passages |
| Souffle sans signal | Souffle = tirage × enveloppe du signal × Wear, exactement nul sous −80 dBFS | Mesuré (R05) |
| Souffle qui s’ajoute au gain | Au plus −34 dB sous le signal, soit moins de 0,002 dB par passage, retirés du gain de l’étage | Mesuré : à 100 %, l’énergie ne monte dans aucun mode |
| Continu d’un écrêtage asymétrique | Coupe-continu normalisé à 5 Hz avant l’écrêtage doux, et un second hors de la boucle, sur l’effet ([ADR 0002](adr/0002-boucle-clean.md)) | Mesuré en Clean (R06) |
| Valeur non finie | Entrée assainie et bornée à ±64 comme Confine, état fautif remis à zéro sur sa seule voie | Testé : même son qu’un silence à la place ([ADR 0010](adr/0010-robustesse.md)) |

La troncature compandée fixe un plancher : −99,5 dBFS à 12 bits, −62,6 dBFS à 6 bits. Sous ce niveau l’écho s’arrête net. C’est une dégradation voulue de Wear en Digital.

**Shift et Pitch en Loop déplacent l’énergie** jusqu’à la sortir de la bande. Au-delà de 100 %, l’écho peut donc s’éteindre malgré la couleur orange. Le graphique montre la possibilité d’auto-oscillation, pas sa garantie. À mesurer au prototype.

### Fin de l’écho

Le nombre de passages pour perdre 90 dB dépend de Feedback, puis se multiplie par Time.

| Feedback ramené à | Passages | À 375 ms | À 2 s |
| --- | --- | --- | --- |
| 0 % | 1 | 0,4 s | 2 s |
| 50 % | 16 | 6,0 s | 32 s |
| 80 % | 48 | 18 s | 96 s |
| 95 % | 204 | 77 s | 408 s |

**Ramener le calme d’un seul geste veut dire Feedback à 0** : il reste un passage. Les pertes de Wear raccourcissent les autres durées.

## Latence nulle

Les conversions entourent la boucle au lieu d’y entrer. Trois avantages : elles ne s’accumulent pas, leur retard ne compte qu’une fois, et le direct n’est jamais converti.

- L’aller-retour coûte D échantillons d’hôte, soit 48 avec le demi-bande de la famille (97 coefficients, facteur 2).
- La tête de sortie lit la ligne D échantillons plus tôt que la tête de boucle. **Calculé** : les répétitions tombent exactement à Time, 2 Time, 3 Time, à 20 ms (882 et 960 échantillons) comme à 375 ms.
- La trajectoire de la tête de boucle est celle de la tête de sortie retardée de D. Sans ce décalage, Wobble et les glissements désaccorderaient l’entrée et la boucle.
- Marge à 20 ms et 44,1 kHz : 882 − 48 = 834 échantillons. Wobble dispose donc au plus de 17 ms d’avance ; son excursion est bornée au quart de Time.
- **Pitch.** Son retard moyen se déduit aussi. Le grain effectif est limité à Time. À 20 ms, un grain réglé à 120 ms vaut 20 ms ; la fenêtre affiche la valeur obtenue, comme Depth dans Confine.

| Fréquence de l’hôte | Facteur | Fréquence interne | D |
| --- | --- | --- | --- |
| 44,1 et 48 kHz | 2 | 88,2 et 96 kHz | 48 échantillons |
| 88,2 à 192 kHz | 1 | celle de l’hôte | 0 |

Le facteur 2 est une **hypothèse** : Convect mesure encore −23 à −29 dBc de repliement à fort Drive avec ce filtre. Si la mesure de R12 échoue, essayer d’abord une saturation à primitive (antialiasing par intégration), puis le facteur 4. Le repliement voulu de Digital naît d’une horloge fixée en hertz : il ne dépend pas de l’hôte.

### Descendre sous 20 ms en Clean

Possible, mais non recommandé en V1. À 48 kHz :

| Time | Passages par seconde | Perte pour 0,01 dB par passage | Durée à 99 % | Marge après D |
| --- | --- | --- | --- | --- |
| 20 ms | 50 | 0,5 dB/s | 13,7 s | 912 échantillons |
| 5 ms | 200 | 2 dB/s | 3,4 s | 192 échantillons |
| 2 ms | 500 | 5 dB/s | 1,4 s | 48 échantillons |

Sous 20 ms l’oreille entend une note (200 Hz à 5 ms), les écarts de réponse d’un passage sont multipliés, et `time` changerait de plage selon le mode. Le flanger de Convect couvre 0,25 à 8 ms. **Proposition : garder 20 ms partout.**

## Changements sans clic

- **Mode.** Les deux chaînes traitent la même somme pendant 60 ms : 10 ms d’amorçage, 50 ms de fondu à gain constant, avant l’écriture. En rafale, seule la dernière destination attend. Une troisième chaîne n’est jamais nécessaire.
- **Time.** Vitesse de lecture bornée entre ¼ et 1,52 fois (2 fois pour Tape). De 2 000 à 20 ms, un glissement dure alors environ 3,9 s, 2,5 s pour Tape ; dans l’autre sens, 2,7 à 3,1 s. Une lecture à 4 fois, prévue au départ, casse R08 ([ADR 0004](adr/0004-mouvement-de-time.md)). Les modes à fondu enchaînent les fondus : pas de glissement, mais un effet de crans possible lors d’une automation continue.
- **Stereo.** Fondu de 50 ms sur les gains du croisement.
- **Drive.** La compensation de niveau suit le son dans la ligne : un écho déjà lancé garde celle de son écriture ([ADR 0008](adr/0008-transitions.md)).
- **Réglages continus.** Rampes de 20 ms, en octaves pour les fréquences. Profondeur de Wobble : une seconde, car elle déplace la tête ([ADR 0002](adr/0002-boucle-clean.md)). Traitement interne par tranches de 32 échantillons au plus.
- **Automation.** JUCE ne transmet pas la position des changements dans le bloc. Ils sont lus en début de bloc puis lissés, comme dans Confine et Contort. À 2 048 échantillons, une automation rapide de Time avance donc par marches de 43 ms, lissées.

## Stéréo

| Réglage | Boucle | Sortie | En mono |
| --- | --- | --- | --- |
| **Straight** | Gauche vers gauche, droite vers droite, mêmes tirages des deux côtés | Telle quelle | Somme exacte |
| **Wide** | Comme Straight, mais Wobble opposé et tirages indépendants | Voie droite retardée de 11 ms | Peigne dont le premier creux est à 45 Hz ; 3,3 LU de perte en moyenne, 5,8 au pire (R15) |
| **Ping-pong** | Entrée réduite en mono vers la gauche, puis croisement complet | Doublée, car une seule voie parle à la fois | Toutes les répétitions, niveau constant |

Width agit en mid/side comme dans Confine : **la somme mono ne change jamais**. Sur une source mono en Straight, il n’y a pas de signal latéral et Width reste sans effet. Le décalage de 11 ms est gardé après écoute : de 6 à 25 ms, l’utilisateur n’entend presque pas de différence. Détails et seuil de R15 dans l’[ADR 0007](adr/0007-stereo.md).

## Ducking

Le détecteur est `engine/Ducker.h` de Confine, repris tel quel avec sa notice, espace de noms excepté. Seule la plage de Release change, jusqu’à 3 000 ms, dans la table de paramètres. Il lit l’entrée brute avant tout traitement, ou le bus auxiliaire, jamais les deux. La réduction Effect s’applique après Width, Dry sur le direct, toutes deux avant Mix. La boucle n’en sait rien.

- Bus auxiliaire mono ou stéréo, lu avant toute écriture en place. Absent, il vaut zéro.
- Bypass met les deux quantités à zéro par leur rampe.
- L’adaptation de Convect a une signature différente et quelques gardes de plus. **Partir de Confine**, qui fait foi.

La maquette contient un portage JavaScript de ce détecteur. Comparé à la classe C++ sur 3 s de signal, avec deux changements de réglages, il s’en écarte de 0,01 dB au plus entre 44,1 et 192 kHz. L’écart vient des calculs en simple précision de l’original.

## Session et presets

L’état version 1 garde les paramètres actifs dans les enfants `PARAM` de `Converse`, en unités physiques. Les attributs `active` (0 pour A, 1 pour B), `preset` et `mixLocked` décrivent le bandeau. `OTHER` contient le nom et les paramètres de la case inactive. En son absence, B copie A à la première sélection. Les sessions CNVS-30 sans bandeau se rouvrent sur A, verrou désactivé.

Le lecteur vérifie les deux cases avant d’écrire. Il refuse les versions inconnues, les identifiants connus en double et les valeurs non numériques ou non finies. Il borne les valeurs, rétablit les défauts absents, ignore les identifiants inconnus et préserve les éléments d’extension à la racine. Chaque case dispose de 100 gestes annulables. Le rappel d’une session vide les deux historiques. Le moteur lit toujours les valeurs atomiques en début de bloc.

Un fichier `.converse` contient les valeurs d’une seule case. Le nom affiché vient du fichier. Le rappel préserve Bypass et, si le verrou est actif, Mix. Chaque chargement constitue une action annulable. Le verrou est commun aux deux cases et reste hors des paramètres automatisables.

## Bypass, remise à zéro et veille

- **Bypass.** Le direct revient bit pour bit après 20 ms. L’entrée de la boucle se ferme. Au retour, l’écho rentre en fondu.
- **Bus CLAP.** À la révision figée, l’adaptateur JUCE publie uniquement les dispositions par défaut et déclare toute lecture d’état réussie. `cmake/ConverseClap.cmake` adapte une copie dans le répertoire de compilation. L’hôte peut choisir les quatre combinaisons de bus mono et stéréo avant activation. La lecture d’état vérifie le XML et sa version avant de signaler le succès. Lors d’une mise à jour de la dépendance, vérifier les points d’insertion et relancer `clap_ports` et clap-validator.
- **CLAP dans Reaper.** Le bypass du plugin et celui de l’hôte se confondent si le premier est déclaré comme bypass. `getBypassParameter()` renvoie donc `nullptr` en CLAP seulement, comme dans l’ADR 0005 de Convect.
- **Premier bloc.** Tant qu’aucun son n’est entré, un réglage ou un tempo s’applique d’un coup ([ADR 0009](adr/0009-tempo.md)).
- **Remise à zéro par l’hôte.** Contort sautait de 12 dB parce qu’une correction de niveau repartait de zéro. Converse n’a aucune correction de niveau qui s’apprend : les compensations sont des fonctions fixes des réglages. Les suiveurs d’enveloppe du souffle et des compandeurs se remettent à zéro en même temps que la ligne qu’ils suivent.
- **Veille.** Adaptée de l’ADR 0018 de Confine : l’effet est sauté quand l’entrée, la ligne et la sortie sont restées sous −140 dBFS plus longtemps que la mémoire. Décidée à l’échantillon près ; au réveil, tout ce qui bouge est où il aurait été ([ADR 0011](adr/0011-charge-et-veille.md)). Le détecteur continue.
- **Traîne annoncée.** Infinie si l’estimation du gain de boucle atteint 1, sinon passages × Time. Écart à corriger depuis CNVS-30 : la valeur publiée est encore fixe à 30 s. Le moteur ne coupe pas les répétitions à cette limite, mais l’hôte peut écourter un export.

## Temps réel

Moteur C++20 sans JUCE. Toute la mémoire est réservée dans `prepare()`. Aucune allocation, aucun verrou, aucune entrée-sortie dans `process()`. Dénormaux désactivés à l’entrée. Mesures vers l’interface par atomiques. Ligne de 2,2 s : 3,4 Mo en stéréo à 192 kHz (calcul).

## Composants repris

Copies adaptées, notices conservées, sans aucun chemin vers les autres projets.

| Source | Élément | Usage |
| --- | --- | --- |
| Confine | `engine/Ducker.h`, `Ramp.h` | Tels quels |
| Confine | `engine/Ceiling.h` | Écrêtage doux et coupe-continu normalisé |
| Confine | `engine/Tempo.h` | Règle identique, liste étendue aux triolets et minimum de 20 ms |
| Confine | `engine/ParamTable.*`, `plugin/` (état XML, presets, A/B, Undo) | Structure, table remplacée |
| Confine | `ui/` : Theme, Fonts, Knob, ControlGesture, ValueEntry, PresetBar, CompareBar, HelpBar, SourceSwitch, DuckMeter | Dessin et gestes |
| Contort, via Convect | `engine/Oversampler.h` | Demi-bande de 97 coefficients |
| Convect | Bypass séparé en CLAP | Principe de l’ADR 0005 |
| Aucun | Ligne à retard | Celle de Convect est limitée à 40 ms et à l’interpolation linéaire, dont les pertes s’accumuleraient. Lecture à 8 points, [ADR 0001](adr/0001-interpolation-de-la-ligne.md) |

À la date de lecture, Contort et Convect avaient des changements non validés. La révision exacte de chaque fichier repris sera notée au moment de la copie.

## Projet et cibles

`engine/`, `plugin/`, `ui/`, `tests/`, `tools/`. Révisions figées de la famille : JUCE 9.0.7 (`ae9ad0d7`), clap-juce-extensions (`cacbc07d`), Catch2 3.16.1 (`08092139`).

| Plugin | Code | Identifiant |
| --- | --- | --- |
| Confine | `Cnfn` | `org.confine.confine` |
| Contort | `Cntr` | `org.confine.contort` |
| Convect | `Cvct` | `org.convect.audio.modulation` |
| **Converse** | `Cnvs` | `org.confine.converse` |

Le fabricant est `Cnfp` pour les quatre. Aucun conflit dans les `CMakeLists.txt` lus.

| Système | Formats | Prévu | Compilé | Validé en hôte |
| --- | --- | --- | --- | --- |
| macOS arm64 | AU, VST3, CLAP | Oui, priorité 1 | Oui, universels `6c24760` | Oui, Live AU et VST3, REAPER AU, VST3 et CLAP |
| macOS x86_64 | AU, VST3, CLAP | Oui, priorité 2 | Oui, universels `6c24760` | Non testé en hôte, recette reportée |
| Windows et Linux x86_64 | VST3, CLAP | Oui, en CI | Échec sur `23bdd42`, correctifs à confirmer | Non testé |

[Recette CNVS-51](CNVS-51-recette.md) validée globalement par l’utilisateur sur les cinq combinaisons en natif. Les essais Intel en hôte sont reportés et ne bloquent pas la clôture arm64. Sur macOS 26.6.2, les trois copies utilisateur ont été comparées aux binaires compilés et leurs signatures vérifiées. AU passe auval en arm64 et en x86_64 sous Rosetta. VST3 passe pluginval 5 et 10 en natif. En arm64, clap-validator compte 34 succès, 10 tests ignorés, aucun échec ni avertissement. Les 35 tests du processeur et de l’éditeur passent en Release natif (9 970 assertions). Les essais sous Rosetta sont à consigner séparément des essais sur matériel Intel.

## Références

- Manuel public de Replika XT : [section Delay](https://native-instruments.com/ni-tech-manuals/replika-xt-manual/en/delay-section), [section Style](https://native-instruments.com/ni-tech-manuals/replika-xt-manual/en/style-section), [section Modulation](https://native-instruments.com/ni-tech-manuals/replika-xt-manual/en/modulation-section). Lu par extraits de recherche, pas en entier. Il confirme les deux idées retenues : des natures d’écho qui partagent les mêmes réglages, et une modulation combinable avec chacune. Aucune écoute comparative n’a eu lieu.
- Retards à transistors : [Practical Modeling of Bucket-Brigade Device Circuits](https://dafx.de/paper-archive/details/JhVfAOFXD1lAtctkMTUODg) et [A Combined Model for a Bucket Brigade Device and its Input and Output Filters](https://dafx.de/paper-archive/details/KbFTgvcTMmHQ2bHZvOUekw). Résumés seulement, à lire avant le prototype Bucket.
