# CNVS-41 — La conversation

Le dessin reprend les contours, les points et les marches de [la maquette](ui/mockup.html). La position des répétitions découle de Time et du tempo. Pour la hauteur, la durée et la couleur, le calcul du moteur prévaut sur les approximations du prototype.

## Calcul

- `engine/LoopResponse.h` donne le gain linéaire à petit signal d’un passage, avant multiplication par Feedback. Le calcul emploie la fréquence interne de `Converter`, les seuils et coefficients de Low cut et High cut, les mêmes fréquences de coupure Clean et une instance indépendante de `WornShape` pour les quatre autres modes. Elle reprend notamment la compensation de Tape et le mélange de filtres de Digital.
- `ui/LoopEstimate.h` suit 28 bandes de 40 Hz à 16 kHz. Pour une bande de gain H et un retour g, la répétition k a pour amplitude Hᵏ × gᵏ⁻¹. La hauteur vient de la moyenne énergétique pondérée par 1/(1 + f/300), affichée de −48 à 0 dB. La durée correspond au premier passage sous −60 dB. Au-delà des 400 passages calculés, la fenêtre annonce une extinction lente.
- L’orange indique qu’au moins une bande peut s’entretenir. Un Feedback supérieur à 100 % avec un gain maximal inférieur à 1 donne « Held back by the filters ». Le niveau global peut commencer par décroître alors qu’une bande étroite s’entretient.
- La réponse reste une estimation. Les chemins parallèles sont supposés en phase. Les modulations, la saturation, le bruit, la quantification et les déplacements de fréquence ne sont pas simulés échantillon par échantillon. Motion illustre le nombre de transformations. La réduction mesurée atténue le dessin selon les proportions Effect et Dry.
- Tout le calcul et le dessin se font côté interface. Le processeur publie la fréquence à la préparation. Aucun calcul de graphe ne s’ajoute à `processBlock`. Le minuteur à 30 Hz ne redessine un panneau inchangé que si une valeur affichée évolue.

## Contrôles reproductibles

```sh
cmake --build --preset release --target converse_plugin_tests
build/release/tests/converse_plugin_tests '[CNVS41]'
```

Les captures sont dans `build/release/tests/tmp/converse_plugin_tests/`. Comparer les dix fichiers `graph-<scène>.png` avec leurs références dans `docs/ui/`. Pour la reconnaissance humaine, présenter uniquement `graph-blind.png` et relever les réponses A à E avant de consulter l’ordre dans `tests/plugin/GraphScenes.cpp`.

| Vérification | Résultat observé en Release sur Apple silicon |
| --- | --- |
| Comparaison visuelle des dix scènes par Terra | Cinq formes reconnues, alternance Ping-pong, tracé orange, annotations Loop et Post et assombrissement Ducking présents |
| Durées natives et maquette | Tape et Ducking 6,4 contre 6,8 s, Motion 14 contre 15 s, Ping-pong 13 contre 16 s |
| Gain sur deux répétitions successives d’un sinus faible à 1 kHz | Écart inférieur à 0,1 dB en Clean, Bucket et Tape à 96 kHz avec les deux coupes actives |
| Seuil de maintien et niveaux | Cinq modes à 44,1, 48, 96 et 192 kHz, Clean neutre, Feedback nul et Runaway clock avec ou sans coupes serrées |
| Dessin hors hôte de 100 images à 2 000 × 432, paramètres en mouvement | 1,65 ms par image en moyenne pour un budget de 33,33 ms. La mesure exclut l’affichage par l’hôte. |

## Reconnaissance humaine

Premier essai sur `graph-blind.png` au réglage par défaut. Trois réponses correctes sur cinq. Digital, Clean et Tape ont été reconnus. Diffuse a été identifié comme Bucket et Bucket comme Diffuse. Ce résultat ne permet pas de conclure à un défaut de dessin.

Deuxième essai sur `graph-blind-2.png`, dans un autre ordre, avec les mêmes réglages pour tous les modes (Wear 78 %, Time 310 ms, Feedback 74 %). Le dessin du plugin reste inchangé. Résultat de 3/5. A (Bucket) a été identifié comme Diffuse et E (Diffuse) comme Bucket. Tape, Clean et Digital ont été reconnus.

La même inversion persiste après changement de position et de réglages. Elle peut tenir à l’association des noms aux formes. La spécification associe le galet à Bucket et le nuage de points qui déborde à Diffuse. Conserver cette correspondance pour rester fidèle à la maquette.

L’utilisateur accepte cette limite de reconnaissance immédiate et estime que les formes s’apprennent vite. CNVS-41 est clos avec cet écart au critère de 5/5. Les dessins restent inchangés.
