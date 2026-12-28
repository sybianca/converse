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

## Bucket : le départ d’un geste lent

À l’écoute, un geste lent sonnait « cranté ». Le glissement lui-même est lisse, mais il partait trop sec, et la boucle rejoue ce départ à chaque passage : la hauteur montait en escalier, d’environ 60 cents par répétition. L’inertie de Tape l’arrondit déjà.

La constante de Bucket dépend maintenant du chemin à parcourir : 80 ms sous 4 ms d’écart, 16 ms au-delà de 12 ms, valeur intermédiaire entre les deux. Un geste lent part donc doucement (14 cents au plus en 20 ms) et un saut garde ses 278 ms.

## Ajustements après l’écoute de CNVS-12

- **Bucket, gardé.** Passe-bas de 1 500 Hz et passe-haut de 450 Hz à Wear 100, au lieu de 900 et 320. À Wear 55, 3 kHz au lieu de 2,3. Préféré deux fois sur trois à l’aveugle. R03 : 3,02 dB sur la phrase d’origine, pour un seuil de 3.
- **Tape, essayé puis retiré.** Pleurage réduit de 7 à 4,4 ms, avec un passe-haut et une bosse plus marqués. L’ancienne version a été préférée trois fois sur trois : elle revient telle quelle.
