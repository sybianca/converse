# ADR 0006 : l’emballement et le retour au calme

Statut : mesuré le 28 décembre 2026 (CNVS-15). **Tape compensé : retenu par l’utilisateur le même jour, face à l’ancien.**

## Où l’écho s’entretient vraiment

Feedback qui maintient un son faible, une fois qu’il ne reste que la bande la mieux conservée. Drive et Wobble à 0, Time à 100 ms. Tape y figure **avant** la compensation décrite plus bas.

| Mode | Wear 0 | 20 | 40 | 55 (ouverture) | 80 | 100 |
| --- | --- | --- | --- | --- | --- | --- |
| Clean | 100 % | 100 | 100 | 101 | 102 | 105 |
| Bucket | 100 | 100 | 100 | 101 | 103 | plus de 110 |
| Tape | 100 | 102 | 105 | **109** | jamais | jamais |
| Diffuse | 100 | 100 | 100 | 100 | 100 | 100 |

Digital tronque les sons faibles jusqu’au silence : la mesure n’y a de sens qu’à Wear 0 (100 %) et 20 (101 %). Sur caisse claire, aux réglages d’ouverture, il s’entretient à partir de 104 % environ.

- **Aucun mode ne s’entretient sous 100 %.** La règle de sécurité tient.
- **100 % n’est la limite exacte que sans usure.** ARCHITECTURE l’annonçait « à tout réglage ». Le passe-haut et le passe-bas de Tape se resserrent, et même la meilleure fréquence perd un peu à chaque passage ; ses brèves pertes de niveau s’y ajoutent.
- Conséquence, avant compensation : à l’ouverture (Tape, Wear 55), la fin de la course de Feedback n’emballait presque rien. À 104 %, l’écho s’éteignait.

### Tape compensé

Les filtres de Tape rendent à chaque passage ce qu’ils retirent à leur meilleure fréquence. Leur gain maximal vaut alors 1 à tout Wear : 0,9998 mesuré au plus bas, jamais plus de 1, à 88,2, 96 et 192 kHz. Les brèves pertes de niveau restent.

| Feedback qui maintient l’écho | Wear 0 | 20 | 40 | 55 | 80 | 100 |
| --- | --- | --- | --- | --- | --- | --- |
| Ancien Tape | 100 % | 102 | 105 | 109 | jamais | jamais |
| Tape retenu | 100 | 100 | 101 | **102** | 104 | 107 |

Caisse claire, réglages d’ouverture, Time 250 ms, niveau de 1 s à 30 s : à 104 %, de −20 à −19 dBFS (ancien : de −22 à −82) ; à 110 %, de −18 à −10 (ancien : de −21 à −27).

Prix : Tape dure plus longtemps à tout Feedback. Phrase aux réglages d’ouverture : la fin de l’écho perd 9 à 10 dB par seconde au lieu de 11. Les autres modes sont identiques à l’octet près.

Comparaison à l’aveugle : jeu `cnvs-15-tape`, ancien Tape au commit `052f8d8`.

## Clean à 104 %

« Trop linéaire » à l’écoute de CNVS-11, sans usure. Mesure : +0,34 dB par passage et un spectre identique, jusqu’à l’écrêtage. C’est la définition de Clean neutre : rien ne change d’un passage à l’autre, sauf le niveau. Aucune évolution n’est ajoutée, car elle serait une dégradation que nul réglage ne commande. Avec Wear, le son évolue.

## Shift et Pitch au-delà de 100 %

Clean neutre, 110 %, niveau après 30 s : Shift +35 Hz −3,5 dBFS, Shift −120 Hz −7, Pitch −12 −6, Pitch +1 −4. Pitch +12 s’éteint : le son sort de la bande en quelques passages. Filter en Loop s’éteint aussi. La couleur orange annonce donc une possibilité, comme prévu.

## Retour au calme

R04 est mesuré dans les cinq modes, avec chaque effet en Loop, neutre et aux réglages d’ouverture. Pire cas : −96 dBFS (Bucket et Shift), pour −90 demandés.

Le souffle de Bucket et de Tape suit maintenant le son en 20 ms au lieu de 25. Sa traîne dépassait le seuil avec Bucket et Shift (−83 dBFS). L’écart avec le son écouté est à −72 dB sous celui-ci.

## Essai : un emballement plus franc (branche `trial/wilder-runaway`), à écouter

L’écoute de CNVS-15 a jugé l’emballement trop sage. Trois changements, à accepter ou à refuser ensemble ou séparément.

1. **Feedback va jusqu’à 125 %** au lieu de 110. Seul le dernier dixième de la course change : (0,9, 102) puis (1, 125). Au maximum, un passage ajoute 1,9 dB au lieu de 0,8. R04, R06 et R07 sont mesurés à 125 %, sans changer leurs seuils.
2. **Tape et Digital s’éclaircissent au-dessus de 104 %.** Jusqu’à 104 %, rien ne change. Au-dessus, sous 600 Hz, le grave monte moins vite que le reste, et la bosse de Tape s’efface, entièrement à 112 %. En Digital, le filtre doux s’efface aussi : ajouté au filtre raide, qui retarde autrement, il retirait jusqu’à 7,5 dB par passage vers 2 kHz. Cette annulation existe toujours sous 104 %. Aucun gain ne dépasse 1 (test).
3. **Pitch en Loop ne remplit plus l’inaudible.** Un passe-haut à 40 Hz agit dans la boucle, à tout Feedback. Au-dessus de 100 %, une chute de plus de 5 demi-tons s’arrête sur un plancher : ce qui passe sous 150 Hz tourne sans être transposé. Mesure à −12 et 125 % : l’énergie sous 30 Hz est 34 dB sous le reste. **Écart avec la règle du gain de 1** : le son transposé et le plancher s’ajoutent, donc le gain peut dépasser 1. Cela n’arrive qu’au-dessus de 100 % de Feedback, où l’écrêtage borne déjà le niveau.

Caisse claire aux réglages d’ouverture, Time 250 ms, niveau à 11 s et centre du spectre :

| | 110 % avant | 125 % essai |
| --- | --- | --- |
| Clean | −13 dBFS, 473 Hz | −6 dBFS, 235 Hz |
| Bucket | −10, 1 167 | +1, 1 147 |
| Tape | −11, 185 | −9, 1 636 |
| Digital | −7, 199 | −4, 583 |
| Diffuse | −10, 224 | −6, 190 |

Le souffle de Bucket et de Tape suit le son en 16 ms au lieu de 20 : à 125 %, sa traîne dépassait R04 avec Bucket et Shift (−81 dBFS, maintenant −96). L’écart avec le son écouté est à −70 dB sous celui-ci.

Écoute à l’aveugle : `tools/render-samples.mjs`, sur les sons de l’utilisateur, jamais versés au dépôt.
