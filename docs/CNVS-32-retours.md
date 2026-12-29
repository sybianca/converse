# CNVS-32 — Retours d’essai en hôte

Version préparée sur macOS 26.6.2 arm64, Converse 0.1.0, révision df2ac73. Live 11 Suite 11.3.43 et REAPER 7.86.

## Préparation

Le dossier local `build/renders/cnvs-32/` contient deux WAV de 8 s, le preset de diagnostic et un projet REAPER sans effet. Pour régénérer les sources et le preset, lancer `python3 tools/host-check.py` depuis la racine. Le script préserve le projet REAPER s’il existe déjà.

Partir à faible volume. Faire une copie distincte par format, avec un seul Converse à la fois sur MAIN. Garder les deux pistes à 0 dB et le panoramique au centre, sans autre effet. Lecture en boucle de 0 à 8 s, 120 BPM, 48 kHz si possible. La piste KEY doit piloter le détecteur sans être audible dans le master.

- **Live** — importer MAIN.wav et KEY.wav sur deux pistes alignées au début, Warp désactivé. Choisir Sends Only pour KEY et laisser ses départs coupés. Sur MAIN, insérer Converse. Déplier le périphérique, activer Sidechain, sélectionner KEY et Pre FX dans Audio From. Pour couper le signal de commande, désactiver le sidechain dans Live. [Routage Ableton](https://help.ableton.com/hc/en-us/articles/209775325-Sidechaining-a-third-party-plug-in).
- **REAPER** — ouvrir CNVS-32.RPP, puis enregistrer sous un nouveau nom. Vérifier que KEY a son Master send désactivé et alimente MAIN en 1/2 vers 3/4 à 0 dB. MAIN doit avoir quatre canaux. Insérer Converse et vérifier les broches du plugin, entrée principale 1/2, auxiliaire 3/4, sortie 1/2. En CLAP choisir Stereo + stereo sidechain si disponible. Pour couper la commande, désactiver uniquement l’envoi.

## Essai à répéter pour chaque format

1. **Sidechain** — choisir A, désactiver Lock Mix et les deux bypass. Utiliser Load pour ouvrir CNVS-32.converse. Attendre un grave stable avec quatre baisses de 24 dB à 1, 3, 5 et 7 s. La commande dure 0,5 s puis la remontée prend environ 150 ms. À 1 et 5 s la gauche commande les deux canaux, à 3 et 7 s la droite. Un sifflement aigu dans le master indique une fuite de KEY. Couper la commande, vérifier que le grave devient constant, puis rétablir la commande. Le Mix à 0 est intentionnel, le test cible Duck dry.
2. **Bypass** — activer Bypass dans Converse, le niveau doit rester constant. Le désactiver, les quatre baisses doivent revenir. Répéter avec le bouton d’activation du périphérique Live ou la case de l’effet dans REAPER. En CLAP, activer le bypass interne, désactiver puis réactiver l’effet REAPER. Le bypass interne doit rester actif et le grave constant jusqu’à sa désactivation. Noter tout clic, blocage ou changement de case inattendu.
3. **Latence** — effet actif, attendre 0 échantillon. Dans Live, activer Options > Delay Compensation, survoler le titre du périphérique et lire la barre d’état. Dans REAPER, vérifier la colonne PDC de MAIN dans View > Performance Meter. Noter « non affichée » si la valeur est indisponible. [Latence dans Live](https://help.ableton.com/hc/en-us/articles/360001820360-Viewing-the-latency-of-a-plugin-or-Live-device) · [Guide REAPER](https://dlz.reaper.fm/userguide/ReaperUserGuide734e.pdf).
4. **Réouverture** — passer sur B et charger Factory > Plain reply avec Lock Mix désactivé. Revenir sur A, activer Lock Mix, laisser le traitement actif et la commande connectée. Enregistrer, fermer le projet et le rouvrir. Attendre A, CNVS-32, Mix 0 %, verrou actif et quatre baisses. Sur B, attendre Plain reply et Mix 30 %. L’historique Undo de Converse doit être vide après réouverture.

## Résultats confirmés par l’utilisateur

Les 20 contrôles sont validés. Aucune anomalie signalée. La latence a été jugée conforme sans relevé chiffré communiqué.

| Hôte | Format | Sidechain | Bypass | Réouverture | Latence |
|---|---|---|---|---|---|
| Live | AU | OK | OK | OK | OK |
| Live | VST3 | OK | OK | OK | OK |
| REAPER | AU | OK | OK | OK | OK |
| REAPER | VST3 | OK | OK | OK | OK |
| REAPER | CLAP | OK | OK | OK | OK |
