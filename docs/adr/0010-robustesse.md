# ADR 0010 : Robustesse

CNVS-24. Statut : mesuré le 29 décembre 2026. **La lecture de R22 attend l’accord de l’utilisateur.**

## Défaut corrigé

La quantification de Digital calculait une constante à son premier passage, dans la fonction. Le compilateur protège ce calcul par une garde, qui peut faire attendre un autre thread. C’est interdit sur le thread audio. La constante est maintenant calculée au chargement du programme. Son identique : 605 rendus comparés à l’octet près.

## R25, sur tous les essais

- **Allocations.** Chaque programme de test remplace `operator new` et `operator delete`, et échoue si l’un d’eux est appelé pendant que le moteur joue (`tests/AllocationGuard.cpp`). Un test vérifie que ce détecteur voit bien une allocation.
- **Verrous, entrées-sorties, allocateur C.** Un test lit les symboles appelés par la bibliothèque du moteur et refuse ceux qui sont interdits (`tests/check_audio_symbols.cmake`, macOS et Linux). `ParamTable` en est exclu : il lit et écrit du texte, hors du thread audio.

## R22 : à quoi comparer

SPEC demande 0,5 LU, une seconde après la reprise, sans dire par rapport à quoi. Trois lectures, sur la nappe :

| Comparaison | Écart | Cause |
| --- | --- | --- |
| Moteur qui ne s’est jamais arrêté | 1,13 LU | Les anciennes répétitions sont parties. À 68 % de Feedback, la ligne met environ 2 s à se remplir |
| Le même, une fois son ancien écho éteint | 0,60 LU | Wobble n’en est pas au même point. Sans aucun arrêt, il fait déjà varier la sonie de 1,6 LU au plus d’un instant à l’autre |
| **Le même, à Wobble 0** | **0,08 LU** | Lecture retenue par le test |

R22 vient de Contort, où une correction de niveau repartait de zéro. C’est ce que la troisième lecture isole. Un second essai le confirme en Clean : la remise à zéro n’enlève que l’ancien écho, à 10⁻⁶ près.

## Mesures

| Essai | Mesure | Limite |
| --- | --- | --- |
| R20, R21 : cinq modes et cinq effets, blocs de 1, 2 048 et tailles tirées au hasard, à 44,1, 96 et 192 kHz | 225 rendus identiques au bit près | identique |
| Dix minutes de réglages aléatoires, à chacune des six fréquences de 44,1 à 192 kHz | aucune valeur hors limites, crête de 2,00 avant Output | 2,00 (+6 dBFS) |
| Après ces dix minutes, écho éteint, contre un moteur neuf | sous −80 dBFS d’écart | −80 dBFS |
| Valeurs non finies à l’entrée | même son qu’un silence à leur place | identique |
| Rafale jusqu’à 3 × 10³⁸, puis une phrase | 0,00 LU d’écart avec la phrase seule | 0,5 LU |
| Dénormaux dans la queue de l’écho | aucun | aucun |

La session aléatoire mélange sauts de réglages, valeurs hors bornes, tempo perdu, mono et stéréo, side-chain absent ou incomplet, blocs de 1 à 2 048 et remises à zéro. Elle est la même à chaque lancement.
