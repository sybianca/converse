# ADR 0011 : Charge et veille

CNVS-25. Statut : mesuré le 29 décembre 2026.

## Veille

Au silence, le moteur coûtait autant qu’en jeu. Il saute maintenant l’écho quand l’entrée, les valeurs écrites dans les lignes et l’effet sont restés sous −140 dBFS pendant 3 s, plus que toutes ses mémoires (2,5 s). La règle vient de Confine ([ADR 0018](https://github.com/sybianca/confine/blob/main/docs/adr/0018-veille.md)), avec trois différences :

| Point | Confine | Converse |
| --- | --- | --- |
| Endormissement et réveil | Pour le bloc entier | **À l’échantillon près**, sinon le son dépendrait de la taille de bloc (R20) |
| Boucle qui s’entretient | Éveillé tant qu’elle sonne | Au-dessus de 100 % de Feedback, **seul un zéro exact endort** : un reste à −160 dBFS remonte tout seul, et doit pouvoir le faire |
| Réglage en mouvement | Éveillé | Éveillé jusqu’à la fin du mouvement, jusqu’à 6 s après un changement de Time |

- Un réglage ou un tempo qui change réveille le moteur. La même valeur reçue de nouveau ne le réveille pas.
- Bypass ferme l’entrée de la boucle : le moteur dort donc aussi sous un son.
- Direct, Mix, Output et ducking continuent.
- **Au réveil, tout ce qui bouge est où il aurait été** : balayage et porteuse de Motion, grains de Pitch, Wobble, tirages du souffle et des pertes. Le rattrapage est une formule, sans durée proportionnelle au sommeil.
- **Exception** : l’horloge d’échantillonnage de Digital reprend où elle était. Sa phase n’est pas un rythme.

Une première version gelait les phases. Écartée : un Motion calé au tempo quittait la grille après chaque long silence.

## Mesures

| Essai | Mesure | Limite |
| --- | --- | --- |
| Reprise après 20 s de silence contre un moteur gardé éveillé, 60 combinaisons | −128,9 dBFS d’écart au plus | −90 dBFS, comme Confine |
| Les 12 de Digital, en sonie | 0,00 dB | 0,5 dB |
| Motion calé à 4/1, après deux heures de sommeil | encore sur son temps | 0,001 d’écart |
| Taille de bloc, veille et réveil compris | identique au bit près | identique |
| Rendus de référence | 605 identiques à l’octet près | identique |

## Charge (R24)

`converse-load` sur M4, blocs de 128, 192 kHz, meilleure prise de chaque cas sur six passages, pire des cas :

| | Charge | Limite |
| --- | --- | --- |
| Sans changement de mode | 4,23 % (2,15 % à 48 kHz) | 5 % |
| Un changement toutes les 250 ms | **4,56 %** | 5 % |
| Rafale sans répit | 6,13 % | publié à part |
| Au repos | 0,14 % (3,0 à 4,0 % avant) | |

Les six passages sont sous la limite : de 4,56 à 4,63 % avec changements de mode. Mac très occupé, un passage isolé a donné jusqu’à 5,3 %. La surveillance du silence coûte au plus 0,5 % de cycles de plus en jeu, soit 0,02 point.

## Pire bloc

`converse-load blocks` : Shift, Wide, les cinq modes à tour de rôle. La même seconde est jouée 25 fois et chaque bloc garde son meilleur temps, ce qui écarte les interruptions du système. En part du temps que dure un bloc :

| Blocs | Sans changement | Pire bloc en rafale |
| --- | --- | --- |
| 48 kHz, 32 / 128 / 1 024 | 2,3 / 2,2 / 2,1 % | 3,6 / 3,4 / 3,2 % |
| 192 kHz, 32 / 128 / 1 024 | 4,7 / 4,6 / 4,4 % | **7,6 / 6,7 / 6,5 %** |

L’hôte dispose de 100 % : même le pire bloc en prend moins d’un dixième.
