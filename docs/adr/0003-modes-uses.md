# ADR 0003 : Bucket, Tape, Digital et Diffuse

Statut : acceptée le 28 décembre 2026 (CNVS-12). Bucket éclairci après écoute : [ADR 0004](0004-mouvement-de-time.md). **Les valeurs sonores restent des hypothèses à écouter.** Clean n’a pas changé d’un bit depuis son écoute.

## Écarts avec ARCHITECTURE

| Mode | Prévu | Mesuré | Retenu |
| --- | --- | --- | --- |
| Bucket | Compression, circuit, filtre, souffle, expansion | À Feedback 100 %, l’énergie monte d’un facteur 5 à 70 en 20 s : le filtre retient le son pendant que le gain bouge, et chaque attaque ressort amplifiée | Les deux gains au même instant, autour du circuit. Filtre et souffle ensuite. Un son faible attaque toujours le circuit comme s’il était plus fort |
| Tape | Saturation avec préaccentuation | Repliement à −38 dBc à 9 kHz (R12 demande −60) | Saturation calculée par sa primitive, préaccentuation de 7 dB : −68 dBc |
| Digital | Marches de l’horloge laissées brutes | À Wear 0, image à −33 dBc à 17 kHz (R13 demande −60) | Second filtre raide à la lecture. Il s’efface de 0 à 40 % de Wear, et les marches apparaissent |
| Diffuse | Étages jusqu’à 40 % de Time | Avec 40 % de Time au plus, le nuage prend 43 ms de retard par répétition, le rythme se perd dès la troisième (R23) | 6 % de Time au plus, et la tête de boucle lit plus tôt de 75 % de la durée des étages |

Le souffle n’est donc plus entre deux gains. Il respire quand même : sa puissance suit celle du son, à −34 dB au plus, et s’annule sous −80 dBFS. L’étage perd exactement ce que le souffle ajoute.

La tête de sortie de Diffuse n’est pas avancée : l’attaque de la première répétition reste sur le temps.

## Valeurs, de Wear 0 à Wear 100

| Mode | Aigus | Graves | Le reste |
| --- | --- | --- | --- |
| Bucket | Ordre 4, 7 kHz à 900 Hz | 20 à 320 Hz | Souffle ; Drive écrase plus tôt l’alternance négative |
| Tape | Ordre 2, 14 à 2,2 kHz | 25 à 190 Hz | Bosse de 2,5 dB à 180 Hz, souffle, pertes de 35 à 90 ms |
| Digital | Ordre 14, à 43 % de l’horloge | Aucune perte | Horloge de 32 à 4,8 kHz, de 12 à 6 bits, repliement |
| Diffuse | Un pôle, 14 à 2,8 kHz | Aucune perte | Quatre passe-tout, de 0,7 à 40 ms |

Ces courbes s’éloignent de celles de la maquette, qui n’étaient qu’une estimation. CNVS-41 reprendra celles du moteur. La voix de Digital est à 13,8 kHz, au lieu de « vers 15 kHz ».

L’étage de 40 ms de Diffuse demande Time à 1,3 s environ. En dessous, les étages raccourcissent ensemble.

| Mode | Wobble à 100 % |
| --- | --- |
| Bucket | Sinus de 0,8 Hz, 30 cents |
| Tape | Pleurage sous 1,5 Hz et scintillement vers 8 Hz, irréguliers |
| Digital | Vitesse tenue 83 ms puis changée d’un coup ; l’horloge varie de 6 % |
| Diffuse | Longueur des étages, 0,5 Hz, en quadrature |

## Même son à toute fréquence

- Tout hasard suit une horloge en hertz à graine fixe, et non le compte des échantillons. Les horloges partent quand le premier échantillon arrive dans la boucle.
- Les filtres de Digital retardent le son d’une durée constante. Avec la forme calée des autres modes, l’horloge coupait l’onde ailleurs à 192 kHz : 11 dB d’écart à 5 kHz.

## Mesures : ce que les tests ajoutent à SPEC ou précisent

- **R03, R11, R28.** Une répétition ne s’isole que si la source est plus courte que Time : 1,5 s de source, Time à 2 s, le reste aux réglages d’ouverture.
- **R03.** Une bande sous −80 dB du total ne compte pas : elle gonflerait l’écart sans s’entendre. La mesure est faite sur la phrase d’origine et sur la phrase brillante.
- **R23.** Au Time d’ouverture, 375 ms, et à 750 ms. À 250 ms, la caisse claire (350 ms) remplit déjà les intervalles : Clean n’y dépasse pas 7 à 9 dB. Diffuse y tombe à 3 dB, affiché sans être jugé.

## Ce qui manque encore

- Changer de mode en cours de jeu est immédiat, sans fondu entre les chaînes : CNVS-22.
- Les tirages sont les mêmes à gauche et à droite, sauf en Wide depuis CNVS-20 : [ADR 0007](0007-stereo.md).

## Digital moins sourd

**Retenu par l’utilisateur le 28 décembre 2026, après écoute à l’aveugle, avec la nouvelle méthode de R11.**

L’écoute de CNVS-15 a jugé Digital « sourd » et « étouffé ». Cause mesurée : deux fois, ce mode ajoutait deux chemins qui n’avaient pas le même retard, et ils s’annulaient en partie.

| Perte par passage | 800 Hz | 1 200 Hz | 2 000 Hz | 3 000 Hz |
| --- | --- | --- | --- | --- |
| Wear 20, avant (marches brutes et lissées) | 0,7 dB | 1,5 | 4,6 | 15,4 |
| Wear 55, avant (filtre raide et filtre doux) | 1,6 | 3,4 | 7,5 | 3,3 |
| Wear 55, retenu | 0,5 | 1,0 | 2,5 | 5,8 |

**Marches de l’horloge.** Alignées entièrement. À Wear 20, la perte à 2 kHz passe de 4,6 à 0,4 dB.

**Filtre raide et filtre doux.** Alignés à 55 %. Alignés entièrement, la cinquième répétition ne diffère plus de la première que de 1,5 dB, contre 3 demandés par R03 : l’usure disparaît. Le reste de décalage est donc gardé comme usure voulue, commandée par Wear. Il creuse plus haut, au-dessus de 3 kHz. R03 : 3,3 dB.

**Piste écartée.** Amincir le grave avec Wear passait tous les tests, mais éteignait l’écho à Wear 100 (−86 dBFS à la cinquième répétition). R11 comparait alors deux silences. R03 et R11 refusent maintenant une répétition sous −60 LUFS.

**R11 en Digital se mesure sur huit prises.** À Wear 100, la troncature à 6 bits rend une prise unique imprévisible : à fréquence identique, 0,05 dB de moins à l’entrée change une bande de 0,8 à 2,7 dB, avec l’ancien Digital comme avec le nouveau. Le test moyenne donc huit niveaux d’entrée espacés de 0,05 dB. **Le seuil de 1 dB ne change pas ; le changement de méthode est accepté.** Résultat : 0,9 dB au pire.

Au-dessus de 112 % de Feedback, rien ne change ou presque : le filtre doux y était déjà retiré. Écoute : `tools/render-samples.mjs digital`, ancien Digital au commit `5bbb8a4`.
