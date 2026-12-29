# ADR 0008 : Transitions

CNVS-22. Statut : accepté le 29 décembre 2026, mesures et écoute.

## Décisions

| Changement | Réalisation |
| --- | --- |
| **Mode** | Deux chaînes traitent la même somme pendant 60 ms : 10 ms d’amorçage sans être entendue, puis 50 ms de fondu à gain constant. La nouvelle part des horloges, des tirages et des rampes de l’ancienne. Un mode demandé pendant ce temps attend, et seul le dernier compte. |
| **Drive** | La compensation de niveau suit le son dans la ligne (`LateGain`). |
| **Wear en Diffuse** | Les diffuseurs tournent aussi à Wear 0, sans être entendus. Ils entrent et sortent par un fondu de 20 ms. |
| **Pitch au retour de Wide** | Si Grain a changé pendant Wide, les grains des deux voies ne tombent plus ensemble : la voie droite rejoint la gauche par un fondu de 50 ms. |
| **Motion, Loop et Post, Stereo** | Déjà fondus en 50 ms depuis CNVS-14 et CNVS-20. Mesurés ici pour la première fois. |

Réglages tenus : 605 rendus identiques à l’octet près à ceux d’avant.

## La compensation de Drive

Drive baisse le niveau dans la boucle, et une compensation le rend en sortie. Elle changeait tout de suite, alors que l’écho entendu avait été écrit avec l’ancien Drive : **jusqu’à 15 dB de trop ou de moins pendant toute la durée de Time**. Ce n’est pas un clic, mais R08 échouait. La sortie applique maintenant la compensation du moment où le son entendu a été écrit. Conséquence : bouger Drive ne change plus l’écho déjà lancé, seulement les suivants.

## R08 et R10

R08 couvre les 33 réglages dans les cinq modes, à Drive et Wear 0 puis à 30 et 55 : huit sauts par seconde et balayage, en Loop et en Post pour Motion. SPEC ne vise que les réglages continus ; les choix sont ajoutés. Le détail du calcul :

- **Sous −70 dBFS, un cas est accepté** même s’il dépasse de plus de 3 dB les réglages tenus. Sinon un écart de −114 à −146 dBFS, inaudible, compterait comme un échec.
- **Un réglage tenu qui dépasse déjà −70 dBFS en Clean neutre** (Pitch et Shift dans la boucle) est jugé à +3 dB, comme ailleurs.
- **Un choix** est comparé à toutes ses valeurs, puisque le balayage les traverse. Pour Loop et Post, l’effet éteint en fait partie : de Post à Loop, on entend pendant un Time l’écho déjà écrit sans l’effet.
- **Time synchronisé** saute de 1/8 à 1/8 pointée, soit 250 et 375 ms, comme Time dans CNVS-13.
- **Drive** est jugé de 0 à 50, de 50 à 100, puis de 0 à 100 %. **De 0 à 100 % d’un coup, Tape à Wear 55 dépasse : +3,3 dB pour +3. Écart accepté par l’utilisateur**, testé à +3,5 dB. Le passage traverse Drive 50 %, qui tient à lui seul −53,9 dBFS, contre −53,5 pour les sauts et −56,8 pour le plus fort des deux extrêmes.

| R10, un changement toutes les 20 ms pendant 10 s | Avant | Après | Limite |
| --- | --- | --- | --- |
| Modes, Straight, Wear 0 | 0,447 | 0,069 | 0,133 |
| Modes, Wide, Wear 55 | 0,474 | 0,139 | 0,346 |
| Modes, Ping-pong, Wear 100 | 0,530 | 0,318 | 0,574 |
| Pitch au retour de Wide, Post | 0,472 | 0,166 | 0,214 |

Contenu de la ligne après 100 changements en 2 s : conservé à 1,1 LU près, Wear et Wobble à 0. Aux réglages d’ouverture, les répétitions perdent 6 à 9 LU, soit jusqu’à 3 de plus qu’avant les fondus : deux sons usés différemment ne s’additionnent pas tout à fait. Un fondu à puissance constante l’éviterait, mais son gain dépasse 1 et casserait la règle de stabilité.

## Charge

192 kHz, Shift, Wide, le pire cas de `converse-load` :

| | Charge |
| --- | --- |
| Sans changement de mode | 4,2 % |
| Un changement toutes les 250 ms (Tape et Digital) | 4,65 % |
| Rafale sans répit (Tape et Digital) | **6,1 %** |

R24 (5 %) est tenu avec quatre changements par seconde. Il ne l’est pas dans une rafale continue, cas que CNVS-25 publie à part.

## Écoute

`tools/render-samples.mjs transitions`, sur les sons de l’utilisateur, au tempo de chacun, à l’aveugle. Notes sur 5 :

| Groupe | Avant | Après |
| --- | --- | --- |
| Cinq modes à tour de rôle, synthé | 5 | 5 |
| Modes en rafale, basse | 5 | 5 |
| **Drive de 0 à 100 % et retour, voix** | **3** | **5** |

- Le fondu entre modes ne s’entend pas sur ces sons : les mesures le justifient, pas l’écoute. La compensation de Drive, elle, s’entend.
- Effets de Motion enchaînés : 5 en Loop, 4 en Post, sans remarque. Straight, Wide et Ping-pong à tour de rôle : 5. Width de 0 à 200 % en Ping-pong : 5.
- Un souffle remarqué dans le premier groupe, identique avant et après. Mesuré sur le même son, mode tenu, Wear 55 : la part au-dessus de 8 kHz est à −21 dB de l’écho en Digital, contre −43 à Wear 0 et −42 à −56 dans les autres modes. Le grain de Digital est donc la cause probable.
