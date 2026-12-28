# ADR 0004 : mouvement de Time, Bucket et Tape ajustés

Statut : acceptée le 28 décembre 2026 (CNVS-13). **Les valeurs sonores restent des hypothèses à écouter.** À Time fixe, Clean, Digital et Diffuse n’ont pas changé d’un bit depuis CNVS-12.

## Ce que fait chaque mode

| Mode | Mouvement | Mesuré, de 375 à 250 ms (R09) |
| --- | --- | --- |
| Clean, Diffuse | Fondu de 50 ms entre deux têtes fixes | Hauteur stable |
| Bucket | Glissement immédiat, constante de 16 ms | Hauteur revenue en 278 ms (moins de 300) |
| Tape | Glissement du second ordre, deux constantes de 100 ms | 823 ms (400 à 1 500) |
| Digital | Une vitesse tenue 40 ms, puis une autre. Chaque palier couvre la moitié du reste, 4 ms d’une vitesse à l’autre | 7 paliers (au moins 3) |

Chaque glissement finit exactement sur sa cible, sur un échantillon entier.

## Écart avec ARCHITECTURE : la vitesse

ARCHITECTURE prévoyait une lecture jusqu’à 4 fois plus rapide. Quand Time saute 8 fois par seconde, les harmoniques ajoutées par la boucle montent alors de deux octaves par passage et ressortent en souffle aigu. En Bucket, Wear 0, au-dessus de 5 kHz : −44 dBFS, contre −119 à Time fixe. R08 autorise 3 dB d’écart.

Retenu : 1,52 fois au plus, 2 fois pour Tape, dont l’inertie suffit. La lecture ralentie reste bornée à ¼.

**Conséquence.** Un grand geste prend du temps : de 2 000 à 20 ms, environ 3,9 s en Bucket et Digital, 2,5 s en Tape ; dans l’autre sens, 2,7 à 3,1 s.

Pour Bucket, la marge est étroite : plus rapide, R08 échoue ; plus lent, le retour dépasse 300 ms.

## Diffuse

Quand Time bouge, les étages changent aussi de longueur, ce qui faisait dévier la hauteur de 21 cents à Wear 55. Ils mettent maintenant 6 s à suivre Time : 3,9 cents (5 au plus). Changer Wear ou de mode garde la vitesse d’avant. L’avance de la tête de boucle est bornée à 10 % de Time.

## Ajustements après l’écoute de CNVS-12

| Mode | Remarque | Avant, à Wear 100 | Après |
| --- | --- | --- | --- |
| Bucket | « Sourd », « étouffé » | Passe-bas 900 Hz, passe-haut 320 Hz | 1 500 Hz et 450 Hz. À Wear 55, 3 kHz au lieu de 2,3 |
| Tape | « Un peu désaccordé ? » | Pleurage de 7 ms, passe-haut 190 Hz, bosse de 2,5 dB | 4,4 ms, 230 Hz, 3,5 dB |

À Wobble 35, la cinquième répétition de Tape s’écarte de −32 à +19 cents, au lieu de −47 à +27. Moins de pleurage rapproche la cinquième répétition de la première : R03 tombait à 2,85 dB. Le passe-haut et la bosse le ramènent à 3,21 dB sur la phrase d’origine. Bucket y est à 3,02 dB, pour un seuil de 3.
