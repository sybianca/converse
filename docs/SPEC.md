# Converse : spécification de conception

Converse est un écho dont chaque répétition s’abîme un peu plus que la précédente. Tant que la phrase joue, il se tient en retrait. Dès qu’elle se tait, il répond.

Version du 28 décembre 2026, avant tout code audio. **Acquis** : ce que le cahier des charges fixe. **Hypothèse** : toute valeur musicale ci-dessous, jusqu’à son écoute.

## Contradictions du cahier des charges

| N° | Ce qui se contredit | Proposition appliquée ici | Accord attendu |
| --- | --- | --- | --- |
| 1 | « Un défaut disparaît quand son réglage revient à zéro », mais Bucket doit rester sombre et Digital granuleux | **Décidé le 28 décembre 2026.** Chaque mode garde sa **voix**, toujours présente. Seules les **dégradations** (Drive, Wear, Wobble) s’annulent à 0 | Donné |
| 2 | Glisser la première répétition verticalement règle Feedback, mais la hauteur de cette répétition ne dépend pas de Feedback | Le geste reste. Pendant qu’il dure, une pente pointillée relie les répétitions et la valeur s’affiche | Non |
| 3 | Ramener le calme d’un seul geste, avec Time jusqu’à 2 s | Feedback à 0 laisse finir un passage : jusqu’à 2 s | Non |
| 4 | Le ducking est au cœur du geste musical, mais son défaut est 0 et les presets de Confine le laissent à 0 | **Décidé le 28 décembre 2026.** Défaut et presets d’usine à 0, comme Confine : le ducking s’active à la main | Donné |
| 5 | Trois réglages par effet, mais Filter demande aussi trois types | Trois potentiomètres, plus un sélecteur Type à place fixe | Non |
| 6 | L’orange signale l’auto-oscillation, mais des filtres serrés l’empêchent au-delà de 100 % | Orange seulement si le gain de boucle estimé atteint 1. Sinon la fenêtre affiche « Held back by the filters » | Non |
| 7 | Release doit suffire pour des phrases lentes, et reprendre la plage de Confine | **Décidé le 28 décembre 2026.** Course prolongée à 3 000 ms, [seul écart](#release-et-phrases-lentes) avec Confine | Donné |

## Dégradations voulues et défauts interdits

| Voulu | Commande | À 0 | Ne dépend pas de |
| --- | --- | --- | --- |
| Saturation, écrêtage | Drive | Étage traversé à l’identique | La fréquence d’hôte |
| Perte de bande au-delà de la voix | Wear | Aucune | idem |
| Souffle lié au signal (Bucket, Tape) | Wear | Exactement nul | idem |
| Pertes de niveau brèves, à bords adoucis (Tape) | Wear | Aucune | idem |
| Repliement, et quantification au-delà de la voix (Digital) | Wear | Pas de repliement ; reste le grain fixe de la voix | idem, horloge fixée en Hz |
| Étalement (Diffuse) | Wear | Étage retiré | idem |
| Pleurage, scintillement, gigue | Wobble | Tête immobile | idem |
| Glissement de hauteur | Mouvement de Time | Aucun quand Time est fixe | idem |
| Grain de transposition | Motion sur Pitch | Aucun si Motion est sur Off | idem |

| Interdit dans tous les modes | Exigence |
| --- | --- |
| Clic, saut de niveau | R08, R09, R10 |
| Continu qui s’accumule | R06 |
| Boucle qui ne se tait pas après la baisse de Feedback | R04 |
| Souffle ou cycle limite sans signal | R05 |
| Repliement hors de Digital | R12 |
| Direct modifié autrement que par Dry, Mix et Output | R01 |

### La voix de chaque mode

Décision acquise : à Drive, Wear et Wobble nuls, un mode garde sa couleur. Elle est constante, dans la boucle, et s’accumule donc à chaque passage. Aucun réglage ne la retire ; Clean est le mode neutre. Les valeurs sont des hypothèses à écouter.

| Mode | Voix à zéro |
| --- | --- |
| Clean | Aucune : pleine bande |
| Bucket | Sombre et rond : passe-bas d’ordre 4 vers 7 kHz |
| Tape | Attaques arrondies : passe-bas d’ordre 2 vers 14 kHz, légère perte sous 25 Hz |
| Digital | Granuleux : passe-bas raide vers 14 kHz, horloge à 32 kHz, 12 bits compandés, sans repliement |
| Diffuse | Adouci vers 14 kHz ; la diffusion elle-même vient de Wear |

## Paramètres

33 paramètres, tous automatisables, `versionHint` 1. Les valeurs par défaut forment l’état d’ouverture, un écho Tape déjà usé.

| Nom d’hôte | Identifiant | Plage | Défaut | Loi |
| --- | --- | --- | --- | --- |
| Mode | `mode` | Clean, Bucket, Tape, Digital, Diffuse | Tape | choix 0 à 4 |
| Time | `time` | 20 à 2 000 ms | 375 ms | log |
| Time sync | `time_sync` | Off, puis 21 notes | Off | choix |
| Feedback | `feedback` | 0 à 125 % | 68 % | par segments, ci-dessous |
| Mix | `mix` | 0 à 100 % | 35 % | linéaire |
| Drive | `drive` | 0 à 100 % | 30 % | linéaire, 0 à 30 dB de poussée |
| Wear | `wear` | 0 à 100 % | 55 % | linéaire |
| Wobble | `wobble` | 0 à 100 % | 35 % | linéaire |
| Low cut | `low_cut` | Off, 20 à 1 000 Hz | Off | log, Off sous 21 Hz |
| High cut | `high_cut` | 1 à 20 kHz, Off | Off | log, Off au-dessus de 19,5 kHz |
| Stereo | `stereo` | Straight, Wide, Ping-pong | Straight | choix 0 à 2 |
| Width | `width` | 0 à 200 % | 100 % | linéaire, mid/side |
| Output | `output` | −24 à +12 dB | 0 dB | linéaire en dB |
| Motion effect | `motion_type` | Off, Phaser, Filter, Shift, Pitch | Off | choix 0 à 4 |
| Motion place | `motion_place` | Loop, Post | Loop | choix 0 à 1 |
| Motion rate | `motion_rate` | 0,02 à 12 Hz | 0,30 Hz | log |
| Motion sync | `motion_sync` | Off, puis 13 notes de 4/1 à 1/16 | Off | choix |
| Phaser depth | `phaser_depth` | 0 à 100 % | 60 % | linéaire |
| Phaser resonance | `phaser_res` | 0 à 100 % | 30 % | linéaire |
| Filter type | `filter_type` | LP, BP, Notch | LP | choix 0 à 2 |
| Filter frequency | `filter_freq` | 80 à 8 000 Hz | 900 Hz | log |
| Filter resonance | `filter_res` | 0 à 100 % | 20 % | linéaire |
| Shift | `shift_hz` | −1 000 à +1 000 Hz | +35 Hz | cubique signée |
| Shift depth | `shift_depth` | 0 à 100 % | 0 % | linéaire |
| Pitch semitones | `pitch_semi` | −12 à +12 | +12 | entier |
| Pitch fine | `pitch_fine` | −100 à +100 cents | 0 | linéaire |
| Pitch grain | `pitch_grain` | 10 à 120 ms | 45 ms | log |
| Duck effect | `duck` | 0 à 100 % | 0 % | linéaire |
| Duck dry | `duck_dry` | 0 à 100 % | 0 % | linéaire |
| Duck source | `duck_source` | Input, Sidechain | Input | choix 0 à 1 |
| Threshold | `duck_threshold` | −60 à 0 dB | −18 dB | linéaire |
| Release | `duck_release` | 10 à 3 000 ms | 150 ms | log |
| Bypass | `bypass` | Non, oui | Non | bypass de l’hôte, sauf en CLAP |

### Lois

- **Feedback.** Segments entre (course, valeur) : (0, 0), (0,5, 80), (0,9, 102), (1, 125). **40 % de la course couvre 80 à 102 %**, soit 0,3 % par pixel. L’affichage passe à une décimale au-dessus de 80 %. La valeur est un gain linéaire : 100 % vaut 1.
- **Time calé au tempo.** 1/64 à 1/1, en droit, pointé et triolet, **rangés par durée** pour que tourner à droite allonge toujours. Règle de Confine ([ADR 0015](https://github.com/sybianca/confine/blob/main/docs/adr/0015-calage-au-tempo.md)) : au-dessus de 2 s la note est divisée par deux, sans tempo 120 BPM s’applique, un écart de tempo de moins de 0,1 % est ignoré. Sous 20 ms elle est doublée. La fenêtre affiche la note et la durée réelle.
- **Vitesse calée.** Même règle, bornes de 0,02 et 12 Hz.
- **Mix.** Linéaire, comme Confine : `sortie = direct + Mix × (effet − direct)`, puis Output. Le verrou de Mix est un état d’interface.
- **Low cut et High cut.** Butterworth à 12 dB par octave, retirés du calcul sur Off. La pente se cumule à chaque passage.
- **Filter.** Balayage fixe de ±1,5 octave autour de Frequency. **Shift depth** module Shift jusqu’à ±100 % de sa valeur.
- **Vitesse partagée.** `motion_rate` est la même grandeur pour Phaser, Filter et Shift. Tout le reste a son identifiant. Pitch n’a pas de vitesse : Fine prend cette place.

### Release et phrases lentes

Baisse minimale entre deux notes, à Effect 100 %. La valeur visée est 24 dB : plus elle chute, plus l’écho remonte entre les notes de la phrase.

| Notes | Silence | Release 150 ms | 500 ms | 1 000 ms | 2 000 ms | 3 000 ms |
| --- | --- | --- | --- | --- | --- | --- |
| Croches à 120 BPM | 250 ms | 0 | 12,4 | 18,2 | 21,1 | 22,1 |
| Croches à 60 BPM | 500 ms | 0 | 0,4 | 12,2 | 18,1 | 20,1 |
| Croches à 40 BPM | 750 ms | 0 | 0 | 6,1 | 15,1 | 18,0 |

**La course de Confine suffit jusque vers 90 BPM.** Pour des phrases plus lentes, 1 000 ms laisse remonter l’écho à mi-hauteur entre les notes. **Écart décidé : `duck_release` va jusqu’à 3 000 ms.** Identifiant, défaut (150 ms), loi logarithmique et détecteur restent ceux de Confine.

- À valeur égale en ms, les gains sont identiques à ceux de Confine (R16). Au-delà de 1 000 ms, la même classe `Ducker` sert de témoin : seule la table de paramètres de Confine borne la valeur.
- Une même position de potentiomètre ne donne plus la même durée que dans Confine. Copier une automation normalisée d’un plugin à l’autre décale donc Release.

## Automation, session et presets

- Valeurs lues en début de bloc, lissées ensuite. Un changement de mode en attente est remplacé par le plus récent.
- État XML de racine `Converse`, attribut `stateVersion` à 1, valeurs réelles par identifiant. Valeur hors plage bornée, identifiant inconnu ignoré, absent ramené au défaut, version supérieure refusée sans rien modifier.
- La session garde aussi les deux cases A/B, la case active, le nom du preset et le verrou de Mix. Ni l’audio, ni Undo.
- Un preset rappelle tout sauf Bypass, et Mix s’il est verrouillé. Les presets d’usine ont Effect et Dry à 0 : en charger un coupe donc le ducking, comme dans Confine. Un preset utilisateur garde les réglages de ducking enregistrés. Presets dans un dossier propre à Converse, extension `.converse`.
- Undo : un geste, une étape. Un historique par case A/B.

## Dix réglages d’écoute

Mêmes valeurs dans la maquette. Les réglages non cités sont à leur défaut, Bypass et ducking à 0. Ces réglages n’ont pas encore été entendus : la dernière colonne dit quoi vérifier.

| Mode | Nom | Réglages | Source et point d’écoute |
| --- | --- | --- | --- |
| Clean | Plain reply | 1/8., Feedback 45, Mix 30, Drive 0, Wear 12, Wobble 0 | Phrase de synthé. Les répétitions restent-elles le témoin neutre des autres modes ? |
| Clean | Thin air | 140 ms, Feedback 97, Mix 50, Drive 45, Wear 85, Wobble 40, Shift +28 Hz en Loop, Ping-pong, Output −5,9 dB | Caisse claire. La spirale devient-elle un son nouveau avant de s’éteindre ? |
| Bucket | Dim corridor | 310 ms, Feedback 58, Drive 25, Wear 40, Wobble 20, Output −0,6 dB | Phrase. L’écho reste-t-il derrière sans disparaître ? |
| Bucket | Runaway clock | 460 ms, Feedback 104, Mix 50, Drive 70, Wear 80, Wobble 55, Low cut 140 Hz, Output −1 dB | Caisse claire. Jouer l’emballement, puis Feedback à 0 : le calme revient-il en un passage ? |
| Tape | Second-hand reel | Valeurs par défaut | Nappe. Tourner Time : entend-on l’inertie de la bande ? |
| Tape | Chewed ribbon | 520 ms, Feedback 94, Mix 50, Drive 75, Wear 95, Wobble 85, Filter BP 1 200 Hz, résonance 60, 0,12 Hz en Loop, Wide, Output +2,4 dB | Phrase. La cinquième répétition est-elle méconnaissable et encore musicale ? |
| Digital | Short memory | 1/8, Feedback 52, Mix 32, Drive 15, Wear 35, Wobble 8, Low cut 180 Hz, Output −1,5 dB | Batterie. Les attaques du direct restent-elles lisibles ? |
| Digital | Broken counter | 187 ms, Feedback 92, Mix 50, Drive 45, Wear 55, Wobble 45, Pitch −5, grain 22 ms en Loop, Ping-pong, Output −5,7 dB | Batterie. Le repliement et la chute de hauteur se distinguent-ils ? |
| Diffuse | Soft crowd | 640 ms, Feedback 62, Drive 10, Wear 15, Wobble 15, Wide, Width 120, Output 0 dB | Nappe et phrase. Compte-t-on encore les répétitions ? |
| Diffuse | Weather front | 900 ms, Feedback 82, Mix 50, Drive 35, Wear 90, Wobble 70, Pitch +12, grain 80 ms en Post, Low cut 120 Hz, High cut 4200 Hz, Wide, Width 150, Output −2,7 dB | Nappe. L’octave reste-t-elle agréable en fin de nappe ? Est-ce encore un écho ? |

## Exigences mesurables

Sauf mention, 48 kHz, blocs de 128, Mix 100 %, ducking à 0. Les seuils repris de Confine sont marqués C. Les autres sont des cibles à confronter au prototype : les changer demande un accord.

| N° | Exigence | Stimulus | Mesure | Seuil |
| --- | --- | --- | --- | --- |
| R01 | Direct propre et latence nulle | Bruit, tous modes, Mix 0 %, puis Bypass | Différence avec l’entrée | Nulle au bit près, latence déclarée 0 |
| R02 | Position des répétitions | Impulsion, Clean, Wear et Wobble 0, 20, 375 et 2 000 ms, 44,1 à 192 kHz, Motion Off, Loop et Post | Instant du maximum des 5 premières répétitions | 1 échantillon d’hôte ; 1 ms avec Pitch |
| R03 | La cinquième est un son nouveau | Phrase, réglages par défaut, chaque mode | Écart spectral par tiers d’octave entre répétitions 1 et 5, ramenées au même niveau LUFS | Au moins 3 dB moyens hors Clean. Clean à Drive, Wear et Wobble 0 : moins de 0,5 dB |
| R04 | Retour au calme | Caisse claire, Feedback 125 % pendant 10 s, puis 0 % ; chaque mode, chaque effet en Loop | Crête après Time + 250 ms (Diffuse : + 500 ms) | Sous −90 dBFS. Pour un retour à F %, durée au plus 1,1 × passages calculés × Time |
| R05 | Silence vrai | 5 s de phrase puis 60 s de silence, Feedback 95 %, Time 100 ms, Wear 100 % | Crête de la dernière seconde | Zéro exact en Digital, sous −120 dBFS ailleurs |
| R06 | Pas de continu | Sinus asymétrique à −6 dBFS, Drive 100 %, Feedback 125 %, 60 s | Moyenne sur 1 s | Sous −60 dBFS |
| R07 | Énergie bornée | Bruit à 0 dBFS, Feedback 125 %, chaque effet en Loop, résonance 100 %, 10 min | Crête de l’effet avant Output | Au plus +6 dBFS (C), valeurs finies |
| R08 | Automation sans clic | Sinus 220,25 Hz à −12 dBFS, balayages et 8 sauts par seconde de chaque réglage continu | Énergie au-dessus de 5 kHz, comparée aux deux réglages tenus | Sous −70 dBFS (C) en Clean, Drive et Wear 0 ; au plus +3 dB ailleurs. Exception acceptée : +3,5 dB pour Drive de 0 à 100 % d’un coup ([ADR 0008](adr/0008-transitions.md)) |
| R09 | Time bouge selon le mode | Sinus 440 Hz, Time de 375 à 250 ms | Hauteur instantanée | Clean, Diffuse : ±5 cents. Bucket : retour en moins de 300 ms. Tape : 0,4 à 1,5 s. Digital : au moins 3 paliers. Aucune rupture de phase |
| R10 | Modes en rafale | Nappe, un changement toutes les 20 ms pendant 10 s | Saut maximal entre échantillons, sonie avant et après | Au plus 1,5 fois le pire mode tenu, plus 0,002 (C) ; contenu de la ligne conservé |
| R11 | Même son à toute fréquence | Phrase rééchantillonnée, 44,1 à 192 kHz, chaque mode, Wear 100 % ; en Digital, moyenne de huit prises à 0,05 dB d’écart | Tiers d’octave de 50 Hz à 10 kHz, répétitions 1 et 5 | Écart de 1 dB au plus |
| R12 | Repliement non demandé | Sinus à 5 et 9 kHz, −12 dBFS, Drive 50 %, hors Digital | Plus forte raie non harmonique | Sous −60 dBc à la première répétition |
| R13 | Repliement voulu | Même sinus, Digital, Wear 0 puis 60 % | Raies repliées | Wear 0 : sous −60 dBc, seul le grain de quantification reste. Wear 60 % : mêmes fréquences à 44,1 et 192 kHz, à 1 Hz près |
| R14 | Loop s’accumule, Post non | Phrase, chaque effet, en Clean à Drive, Wear et Wobble 0, un cycle de Motion par répétition, autres réglages par défaut | Écart avec le rendu sans Motion, répétitions 1 et 5 | Loop : au moins doublé. Post : à 20 % près |
| R15 | Écoute en mono | Phrase et nappe mono, trois réglages Stereo, Width 0, 100, 200 % | Sonie de la somme mono | Width : 0,1 LU. Ping-pong contre Straight : 1 LU. Wide, phrase et nappe dans les cinq modes : perte de 3,5 LU au plus en moyenne, et de 6 LU au plus dans chaque cas |
| R16 | Parité du ducking | Mêmes entrées dans `Ducker` de Confine et de Converse, 44,1 à 192 kHz, réglages mobiles | Gains Effect et Dry, échantillon par échantillon | Identiques au bit près |
| R17 | Ducking transparent à 0 | Phrase, Source, Threshold et Release quelconques | Différence avec un moteur sans ducking | Nulle au bit près |
| R18 | Ducking hors de la boucle | Phrase, Effect 100 % pendant 2 s | Écho après la remontée, comparé à un rendu sans ducking | Identique au bit près une fois le gain revenu à 1 |
| R19 | Sidechain sans signal, bus mono et stéréo | Phrase forte, bus absent, muet, mono, stéréo | Réduction | 0 dB sans signal ; 24 dB ± 0,5 à 6 dB au-dessus du seuil (C) |
| R20 | Taille de bloc | Phrase, blocs de 1, 32, 128, 2 048 et tailles variables, réglages fixes | Différence avec les blocs de 128 | Nulle au bit près |
| R21 | Reproductible | Deux rendus après `reset()`, souffle et Wobble actifs | Différence | Nulle au bit près |
| R22 | Pas de saut à la réactivation | Nappe, Wobble 0, préparation, remise à zéro et réouverture de session | Sonie 1 s après la reprise, comparée à un moteur resté en marche dont l’ancien écho s’est éteint ([ADR 0010](adr/0010-robustesse.md)) | 0,5 LU |
| R23 | Rythme de Diffuse | Caisse claire, Wear 100 %, Feedback 60 % | Autocorrélation de l’enveloppe au retard Time | Pic net, au moins 6 dB au-dessus du creux voisin, jusqu’à la cinquième |
| R24 | Charge sur M4, 128 échantillons, pire mode, changement de mode compris | Phrase | Temps CPU du thread | 5 % d’un cœur (C) |
| R25 | Thread audio | Tous les essais ci-dessus | Allocations et verrous | Aucun (C) |
| R26 | Session | État aléatoire, sauvegarde, rappel, trois formats | Paramètres et rendu | Identiques ; état abîmé refusé sans effet |
| R27 | Fenêtre | Maquette, puis vue native, 75 à 200 % | Contrôles visibles dans les cinq modes, contraste | Tous, 12 px au moins, 4,5:1 (C) |
| R28 | Voix à zéro | Phrase, Drive, Wear et Wobble à 0, chaque mode contre Clean, cinquième répétition à niveau égal | Écart par tiers d’octave de 50 Hz à 16 kHz ; en Digital, aussi le bruit de quantification | Bucket : au moins 3 dB moyens au-dessus de 5 kHz. Digital : bruit mesurable, nul sans signal |

Écoutes obligatoires, qu’aucune mesure ne remplace : R03, R09, R14, les dix réglages, et la voix de chaque mode à Drive, Wear et Wobble nuls.

## Interface

[La maquette](ui/mockup.html) fait référence. Fenêtre de 1 000 × 752 px, comme Confine, de 75 à 200 %.

- **Ordre.** Mode ; Time, Feedback et Mix en grand, puis Stereo, Width et Output ; Drive, Wear, Wobble et filtres ; Motion ; Ducking.
- **Couleurs.** Blanc : direct. Bleu : effet. Orange : la boucle peut s’entretenir.
- **Gestes.** Glissement vertical, 180 px pour la course, 1 200 avec Maj. Double-clic : défaut, ou fin du calage. Molette, flèches, Page haut et bas, Début et Fin. Clic sur la valeur ou Entrée : saisie, virgule ou point, unité facultative, note acceptée sur Time. L sur Mix : verrou.
- **Première répétition.** Horizontal : Time. Vertical : Feedback. Le premier sens net l’emporte jusqu’au relâchement, pour qu’un geste ne dérègle pas l’autre valeur. L’échelle de temps reste figée pendant le geste. Calé au tempo, le glissement saute de note en note.
- **Hauteur des formes.** Échelle en décibels, de 0 à −48 dB.
- **Motion.** Survoler Loop ou Post affiche ×1, ×2, ×3 sous les répétitions : combien de fois chacune a été transformée.

| Mode | Forme |
| --- | --- |
| Clean | Attaque droite, contour net |
| Bucket | S’arrondit en galet |
| Tape | Attaque oblique, contour ondulé, puis entailles |
| Digital | Marches de plus en plus larges |
| Diffuse | Nuage de points qui déborde sur la suivante |

### Ce que la maquette ne prouve pas

Elle est muette. Les instants des répétitions sont exacts. Leur niveau vient d’une estimation sur 28 bandes, leur forme est une illustration. La réduction est calculée par la loi de Confine, sur des enveloppes à 1 kHz et non sur un signal audio. Retour visuel des potentiomètres de Rate, Fine, Grain et Shift depth : la valeur seulement.

## Hors V1

Deux lignes indépendantes, motifs rythmiques, accentuation, éditeur de séquence, lecture à l’envers, gel. Voir [BACKLOG](BACKLOG.md#après-la-v1).

## Questions ouvertes

- [x] **Voix à zéro** (contradiction 1) : oui, chaque mode garde sa couleur. Décidé le 28 décembre 2026.
- [x] **Release** : course prolongée à 3 000 ms, défaut de 150 ms inchangé. Décidé le 28 décembre 2026.
- [x] **Presets et ducking** : aucun preset d’usine n’active le ducking. Décidé le 28 décembre 2026.
