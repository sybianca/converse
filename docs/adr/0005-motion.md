# ADR 0005 : Motion, quatre effets en Loop ou en Post

Statut : acceptée le 28 décembre 2026 (CNVS-14). **Les valeurs sonores restent des hypothèses à écouter.** Motion éteint, le son n’a pas changé d’un bit.

## Ce que fait chaque effet

| Effet | Réalisation | Points précisés ici |
| --- | --- | --- |
| Phaser | Six passe-tout du premier ordre, moyenne avec le son | Balayage autour de 800 Hz, ±2 octaves à Depth 100. **Resonance affine les creux**, comme le dit la maquette. Le gain vaut exactement 1 entre les creux |
| Filter | Filtre à variables d’état, ±1,5 octave | Q de 0,7 à 20, passe-bas divisé par son pic. La fréquence s’arrête à 20 kHz |
| Shift | Deux chaînes de sept passe-tout à 90°, de 20 Hz à 27 kHz | Autre bande latérale à −63 dB. Pôles calculés pour Converse |
| Pitch | Deux têtes glissantes, fondu entre grains | Hauteur et grain ne changent qu’au début d’un grain, quand sa tête est muette |

## Écarts et ajouts

- **Shift coupe sous 25 Hz.** Sous 20 Hz les deux bandes ne se séparent plus. À 100 % de Feedback, un son qui tombait là puis remontait s’additionnait à lui-même : l’énergie montait d’un facteur 3 à 4 toutes les deux secondes.
- **Shift et Pitch coupent à 20 kHz**, divisés par le rapport de hauteur pour Pitch. Sans cela, ce qui monte à chaque passage finirait par se replier.
- **Retard de Pitch.** Déduit des têtes, comme prévu. Quand il change, les têtes le suivent en 500 ms ; plus vite, l’écho entier se désaccorderait.
- **Mise en route de Pitch.** Il remplit d’abord sa mémoire, pendant 140 ms environ, avant son fondu de 50 ms.
- **Grains et vitesse** suivent le temps réel et non le compte des échantillons.

- **Resonance de Filter à 20 % par défaut**, au lieu de 45, décidé après l’écoute : la division par la résonance retirait 10 dB par passage sous la coupure, contre 3,4 maintenant. R14 en Clean passe de 3,38 à 2,03 : la marge est faible.

## R14 : deux façons de mesurer

SPEC demandait la mesure avec les réglages par défaut. Deux causes étrangères à Loop et Post la brouillent : à 0,30 Hz, l’effet n’est pas au même endroit de son cycle à la première et à la cinquième répétition ; et Tape assombrit la cinquième répétition, où il reste donc moins à transformer.

Le test juge le même seuil en Clean, avec un cycle par répétition (0,5 Hz, Time à 2 s). Rapport de l’écart à la cinquième répétition sur l’écart à la première :

| Effet | Loop, test (au moins 2) | Post, test (0,8 à 1,2) | Loop, défauts | Post, défauts |
| --- | --- | --- | --- | --- |
| Phaser | 2,29 | 1,00 | **1,65** | **1,92** |
| Filter | 2,03 | 1,00 | 2,69 | **0,50** |
| Shift | 3,20 | 1,02 | **1,78** | 0,92 |
| Pitch | 3,43 | 0,89 | 2,64 | 0,92 |

En gras, hors du seuil. **Condition de mesure acceptée par l’utilisateur le 28 décembre 2026**, à la clôture de J1.

## Ce qui manque encore

- Changer d’effet ou de place en cours de jeu se fait par un fondu de 50 ms, jugé par R08 et R10 dans l’[ADR 0008](0008-transitions.md).
- Les deux voies bougent ensemble, sauf en Wide depuis CNVS-20 : [ADR 0007](0007-stereo.md).
- **Charge.** 4,4 % d’un cœur au pire (Tape et Shift, 192 kHz), pour 5 % permis par R24, sans changement de mode. Pendant un changement de mode, deux chaînes tourneront : à alléger en CNVS-22 ou 24.
