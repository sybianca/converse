# ADR 0007 : Straight, Wide, Ping-pong et Width

Statut : acceptée le 29 décembre 2026 (CNVS-20), avec un seuil de R15 révisé pour Wide. Straight n’a pas changé d’un bit : 405 rendus comparés avec le commit `4e6bb8c` (cinq modes, quatre effets en Loop et en Post, 44,1, 48 et 192 kHz).

## Ce que fait chaque réglage

| Réglage | Réalisation | Points précisés ici |
| --- | --- | --- |
| Straight | Inchangé | Les deux voies partagent tirages, horloges et têtes |
| Wide | La voie droite a ses propres tirages (souffle de Bucket et de Tape, pertes de Tape) et le Wobble opposé (têtes, horloge de Digital, étages de Diffuse). Elle est entendue 11 ms plus tard, hors de la boucle | La voie gauche est celle de Straight, au bit près |
| Wide avec Motion | Balayage opposé de Phaser, de Filter et de Shift depth ; grains de Pitch décalés d’un quart | Le décalage de fréquence de Shift reste commun : opposé, il annulerait la deuxième répétition en mono |
| Ping-pong | Moyenne des deux entrées vers la gauche, croisement complet du retour, effet doublé en sortie | Voir ci-dessous |
| Width | Mid/side sur l’effet, après la protection à +6 dBFS | Ce que Width ajoute se courbe sous le plafond, dans la place que laisse le centre. Confine écrête chaque voie après Width, ce qui déplace la somme mono au-dessus de +3 dBFS |

- **Sur une sortie mono**, Stereo et Width n’ont aucun effet : la somme mono de Ping-pong est de toute façon celle de Straight.
- **Changement de réglage.** 50 ms pour le croisement et le décalage. Les mouvements de hauteur de Wide s’installent en une seconde, comme la profondeur de Wobble : plus vite, ils désaccorderaient l’écho. Saut mesuré sous la limite de R10. Avec Pitch, si Grain a changé pendant Wide, le retour à Straight pouvait sauter : corrigé dans l’[ADR 0008](0008-transitions.md).

## Ping-pong est doublé en sortie

Une seule voie parle à la fois. Sans compensation, la somme mono perdrait 6 dB face à Straight, pour 1 LU permis par R15. La boucle reçoit la moyenne des deux entrées, donc chaque mode use un son mono comme en Straight, et le gain est appliqué après elle. **Prix : à l’écoute stéréo, l’écho d’une source mono est plus fort de 3 LU qu’en Straight.**

## Coupe-continu de sortie

Celui qui suit la boucle passe de 5 à 10 Hz en Ping-pong, et sur la voie droite de Wide. Sinon R04 échoue en Clean neutre (−86 et −89 dBFS pour −90) : la traîne est plus forte de 6 dB, ou plus tardive de 11 ms. Coût calculé : 0,7 dB de plus à 20 Hz, 0,2 dB à 40 Hz, une seule fois.

## R15 révisé pour Wide

À sonie stéréo égale, deux voies qui ne bougent plus ensemble perdent **3,01 dB en moyenne** une fois sommées. Le premier seuil, 3 LU de perte **au plus**, tombait donc sur la moyenne : un son sur deux passe, l’autre non.

| Perte en mono, réglages d’ouverture | Phrase | Nappe |
| --- | --- | --- |
| Clean | 2,82 LU | 1,87 |
| Bucket | 2,90 | **3,85** |
| Tape | **3,02** | 2,79 |
| Digital | **3,96** | **5,81** |
| Diffuse | 2,62 | **3,32** |

En gras, hors de ce premier seuil. Changer le décalage n’y change rien : de 1 à 30 ms, aucune valeur ne passe dans les dix cas.

| Voie droite | Perte moyenne | Pire cas | Hors du seuil |
| --- | --- | --- | --- |
| 0 ms : tirages et Wobble opposé seuls | 2,5 LU | 3,9 | 4 sur 10 |
| 6 ms | 3,1 | 3,6 | 5 sur 10 |
| 11 ms | 3,1 | 5,8 | 5 sur 10 |
| 18 ms | 2,8 | 4,2 | 4 sur 10 |
| 25 ms | 3,1 | 3,9 | 5 sur 10 |

La perte moyenne est prise sur ces dix cas et sur onze sons de l’utilisateur dans les cinq modes. Essayés sans succès, avec un retard de 6 à 25 ms : mélanger à la voie droite une part de son non retardé (0,3 à 0,7), ou ne pas retarder les graves (sous 250, 500 ou 1 000 Hz).

**Décision de l’utilisateur, le 29 décembre 2026 : garder le son, et juger R15 en Wide sur 3,5 LU de perte au plus en moyenne et 6 LU au plus dans chaque cas.** Mesuré : 3,29 et 5,81. La méthode, les sources, et les seuils de Width et de Ping-pong ne changent pas.

- 3,5 laisse un demi-LU au-dessus des 3,01 dB de la théorie. 6 dB est ce que perdrait la somme si une voie disparaissait.
- Ces seuils sont fixés après la mesure, et de peu au-dessus : ils gardent le son d’une régression, ils ne prouvent pas qu’il est bon.

Écartés : monter Wide de 3 dB, qui l’aurait fait paraître plus fort que Straight ; resserrer Wide.

## Charge

`converse-load`, meilleur de trois prises, pire cas des cinq modes et des cinq états de Motion, à 192 kHz : 4,4 % avant, 4,7 à 4,8 % après, pour 5 % permis par R24. Pire cas en Wide avec Shift ; Tape et Shift en Straight reste à 4,4 %. **Il reste 0,2 % pour le ducking, et le fondu entre deux modes n’est toujours pas compté.**

Depuis, le ducking a porté le pire cas à 4,9 %, puis un allègement à son identique l’a ramené à 4,2 % : voir CNVS-22 dans [BACKLOG](../BACKLOG.md).

## Écoute

`tools/render-samples.mjs stereo`, sur les sons de l’utilisateur, à l’aveugle et au casque.

- **Décalage, 6, 11, 18 et 25 ms** : « tous très larges », « impossible à distinguer », 4 ou 5 sur 5. Seule exception, 18 ms sur une voix, « un peu plus à gauche ». **11 ms gardé.**
- **En mono, batterie dans Tape** : le recul de l’écho n’est pas gênant (environ 3,4 dB à 11 ms). Le pire cas, la nappe dans Digital, n’a pas été écouté.
- Aucun retour sur Ping-pong, Width et Phaser en Wide.

`--wide-delay`, dans `converse-render`, ne sert qu’à ces comparaisons.
