# ADR 0001 : interpolation de la ligne à retard

Statut : acceptée le 28 décembre 2026 (CNVS-11).

## Question

La lecture entre deux échantillons a lieu à chaque passage : sa perte d’aigus s’accumule. ARCHITECTURE prévoyait une lecture cubique, à comparer à un ordre supérieur.

## Mesure

`converse-interp-bench`, polynômes de Lagrange. Perte en dB après **50 passages**, tête à mi-chemin entre deux échantillons (pire cas), fréquence interne de 88,2 kHz (hôte à 44,1 kHz) :

| Points | 5 kHz | 10 kHz | 12 kHz | 16 kHz | 20 kHz | Erreur d’une tête mobile | Coût d’une lecture stéréo |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 2 (linéaire, Convect) | −6,9 | −28,2 | −40,9 | −74,7 | −121,0 | −26,8 dBc | 0,8 ns |
| 4 (cubique) | −0,16 | −2,5 | −5,1 | −15,7 | −36,9 | −47,7 dBc | 1,7 ns |
| 6 | 0,00 | −0,26 | −0,74 | −3,8 | −13,1 | −67,6 dBc | 2,7 ns |
| **8** | 0,00 | −0,03 | −0,11 | −1,0 | −4,9 | −87,0 dBc | 3,9 ns |

L’erreur d’une tête mobile est mesurée sur un sinus à 10 kHz, avec ±5 ms à 0,15 Hz. Cinquante passages réels dans une ligne en simple précision confirment la formule à 0,1 dB près. Les coûts sont mesurés sur une machine non isolée.

## Décision

1. **Lagrange à 8 points.** Le surcoût sur la lecture cubique est d’environ 2 ns. Le gain ne dépasse jamais 1, à aucune fréquence ni position, ce qui préserve la limite de 100 %. Catmull-Rom est écarté : son gain passe au-dessus de 1.
2. **Une tête immobile se pose sur un échantillon interne entier.** Elle lit alors sans aucune perte. Time est arrondi de 6 µs au plus à chaque passage. Seul Wobble demande une interpolation.

## Conséquences

- À Wobble 0, Clean ne perd rien : la cinquantième répétition vaut la première à 0,02 dB près de 1 à 16 kHz (test).
- La lecture demande 4 échantillons de part et d’autre de la tête, sans effet à 20 ms.
- L’arrondi décale la cinquantième répétition de 0,3 ms au plus.
