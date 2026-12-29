# ADR 0009 : Tempo

CNVS-23. Statut : mesuré le 29 décembre 2026.

La règle est celle de Confine (SPEC, « Time calé au tempo »). Trois points n’étaient pas écrits :

| Cas | Décision |
| --- | --- |
| **Premier bloc** | L’hôte donne son tempo avec le premier bloc, pas avant. Tant qu’aucun son n’est entré, tout réglage reçu s’applique d’un coup. Avant, Time glissait depuis sa valeur à 120 BPM pendant les premières répétitions. |
| **Tempo perdu en lecture** | Retour à 120 BPM exactement, même depuis un tempo à moins de 0,1 % de 120. C’est ce que fait Confine. Un tempo nul, négatif ou non fini compte comme perdu. |
| **Tempo qui change en lecture** | Time se déplace comme sous la main, selon le mode ([ADR 0004](0004-mouvement-de-time.md)). La vitesse de Motion change sans saut de phase. |

L’hôte simulé par les tests donne le tempo au début de chaque bloc. La lecture du vrai tempo viendra avec le plugin.

## Mesures

| Cas | Mesure | Limite |
| --- | --- | --- |
| Première répétition, 21 notes, à 40, 120, 400 BPM et sans tempo | sur l’échantillon attendu | 1 échantillon |
| Même son que Time réglé à la main sur la même durée, cinq modes, dès le premier bloc | identique | identique |
| Vitesse de Motion, 13 notes, mêmes tempos | écart sous 10⁻⁶ | 10⁻⁶ |
| Tempo perdu puis retrouvé, cinq modes | identique à 120 BPM donné par l’hôte | identique |
| Tempo qui tremble de 0,09 % | aucun changement | identique |
| Tempo qui change sans réglage calé | aucun changement | identique |
| R08, tempo qui saute huit fois par seconde, en rampe, perdu et retrouvé | sous la limite dans les dix cas | celle de l’[ADR 0008](0008-transitions.md) |

Marge la plus faible de R08 : 3,3 dB, en Digital à Wear 55. Sur l’ancien moteur, quatre des neuf tests échouent.

Charge inchangée : `converse-load` prend 54,6 milliards de cycles avant comme après, à 0,3 % près. Les pourcentages, eux, ont varié ce jour-là de 4,25 à 4,91 % pour le même moteur, selon l’occupation de la machine.

## Limite connue

Un tempo qui bouge déplace Time à chaque pas. En Clean et Diffuse, chaque déplacement est un fondu : une longue rampe de tempo devrait donc user une traîne à 100 % de Feedback, comme dans Confine. Non mesuré ici.
