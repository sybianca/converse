# ADR 0002 : la boucle Clean

Statut : acceptée le 28 décembre 2026 (CNVS-11). **Les valeurs sonores restent des hypothèses à écouter.**

## 1. Un second coupe-continu, hors de la boucle

ARCHITECTURE demande deux choses incompatibles : un coupe-continu « après toute non-linéarité », et l’ordre « coupe-continu, puis écrêtage doux ». L’écrêtage final est lui-même une non-linéarité : il redresse une onde asymétrique, et ce continu sort.

Mesure : sinus et son harmonique 2, crête à −6 dBFS, Feedback 110 %, 60 s. Pire seconde de l’effet, 997 Hz :

| Drive | Sans second coupe-continu | Avec |
| --- | --- | --- |
| 100 % (cas écrit dans R06) | −150 dBFS | −165 dBFS |
| 0 % (cas ajouté) | **−31 dBFS** | −52 dBFS |

**Décision.** L’ordre de la boucle ne change pas. Un coupe-continu identique, à 5 Hz, agit une seule fois sur l’effet, entre la compensation de Drive et la garde.

**Limite connue.** À Drive 0, une boucle à 110 % ne se répète jamais à l’identique : sa moyenne ondule d’une seconde à l’autre, jusqu’à −52 dBFS. Sur la minute entière elle vaut moins de −100 dBFS : rien ne s’accumule. R06 est écrit pour Drive 100 % et tient avec 94 dB de marge.

## 2. Une garde sur l’effet

L’écrêtage borne la ligne à 0 dBFS, mais le filtre de conversion peut dépasser d’un facteur 1,84 et la compensation de Drive ajoute du niveau. L’effet passe donc par la garde de Confine : intact sous +3 dBFS, jamais plus de +6 dBFS.

## 3. Drive

`tanh(p·x) / p`, où 1 + p est la poussée de 0 à 30 dB. À 0 l’étage rend l’entrée telle quelle, sa pente à l’origine vaut toujours 1 et sa courbe est concave : aucun gain ajouté. Le niveau perdu est rendu **hors de la boucle**, pour la moitié de la poussée en dB. C’est une fonction fixe du réglage.

## 4. Filtres calés sur l’analogique

La transformation bilinéaire assombrit les aigus près de Nyquist, différemment à 88,2 et 192 kHz. High cut et le passe-bas de Wear reprennent donc les pôles analogiques et un niveau exact à deux fréquences. L’écart avec la courbe analogique reste sous 0,2 dB par passage jusqu’à 10 kHz, et aucun gain ne dépasse 1 (tests).

Wear va de 10 à 220 Hz pour le passe-haut, de 40 à 4,5 kHz pour le passe-bas, valeurs de la maquette. À 0, les deux sont retirés du calcul.

## 5. Wobble

Dérive sinusoïdale à 0,15 Hz, ±5 ms à 100 %, bornée au quart de Time : 9 cents au plus par passage. **Écart avec les rampes de 20 ms d’ARCHITECTURE** : la profondeur glisse en une seconde. En 20 ms, elle déplacerait la tête au quart de la vitesse de lecture et tordrait la hauteur de près de 4 demi-tons.

Une tête mobile comprime et dilate le temps. L’énergie par seconde oscille donc avec Wobble, même à Feedback 100 %. Elle décroît d’un cycle au suivant.

## 6. Ce qui est provisoire

Le moteur joue la chaîne Clean quel que soit le mode. `converse-render` refuse tout réglage qui n’a pas encore d’effet, pour ne pas tromper l’écoute.
