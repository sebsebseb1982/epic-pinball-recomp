# Handoff — Epic Pinball RECOMP

> **État figé le 30 décembre 2026, après S19 : les treize tables ont leurs règles et le menu PINBALL.EXE est écrit.** Document de transmission pour une autre session. Le projet reste WIP : ne pas le présenter comme jouable, fidèle, byte-exact ou validé sur matériel.

## 1. Objectif et état courant

Reconstruire **Epic Pinball (DOS, 1993)** en **C++20/SDL2** pour Windows, Linux et PortMaster AArch64, par analyse statique REA et reconstruction sémantique native — pas par recompilation byte-exacte du x86.

- Cible : **Complete Collection DOS v2.1 (1995)**. `HELPME.DOC` indique « Version 2.0 » ; les hashes d’exécutables acceptés sont épinglés dans `README.md`.
- Déjà présent : formats et loaders des 13 tables, viewer statique, sandboxes bornés EP1/EP2/EP13, scope EP7 flat-wall, règles/présentation EP1 partielles M3a→M3k, scopes S1a, drain/serve S1b opt-in borné, diverter/edits pixels S2 atomiques, right hole/progression armée S3a/S3b sans multiball, décodeur DMD data-only S4a0 et slice F5 borné S4a (entry/timer 35/eject), SFX/PSM M4, launcher custom et persistance M5a.
- **Le jeu complet reste très loin d’être terminé, y compris EP1 seul.** Hors règles (`--play`), EP3–EP6 et EP8–EP12 sont `data_only`, EP2/EP13 des sandboxes limités et EP7 limité au flat-wall headless.
- Dernières tranches : **S4c/S4d**. Un seul noyau de production, `src/game/ep1_dmd_kernel.*`, porte la liste brute, le délai, le scratch, le fondu et le dernier plot des effets **1, 3, 8 et 9**. Il active l’indice F5 niveau 0, les awards et le jackpot mode 2. Il est **actif par défaut**, launcher compris ; `--legacy-dmd` (avec `--game`) rétablit l’ancienne approximation et ses hashes. Les runners AL=1/AL=3 et le validateur sémantique restent test-only et servent d’oracles.

- **S4e** : `src/game/ep1_sound.*` reproduit `cs:0898..09D6` (file d’un son, délai, sons ponctuels, balayages) et ajoute les sons flippers, lanceur, choc rapide et début de balle. Les traces ne changent pas.

- **S5a** : le right hole lance deux billes aux levels 3/5 (mode 1) et trois au level 7 (mode 2), avec horloge de 30 s, jackpot FB 15 000 000 et double jackpot F5 60 000 000. La caméra suit la bille active la plus basse.

- **S5b** : rampe droite = liaison puis QI × 10 000 ; rampe gauche = basic IO, AI, AI2, database, activation. Mode 4 (virus, 15 000 000 à droite) et mode 3 (super jackpot, 100 000 000 à gauche).

- **S5c** : cycle de bille original à un joueur, **actif par défaut** : écran de bonus payé par palier de multiplicateur, TRY AGAIN si aucun point, tilt, bille suivante, PRESS ENTER, puis high scores. Effets DMD 0, 2, 6 et 100. `--legacy-ball-cycle` rétablit l’ancienne boucle ; `--legacy-dmd` et `--no-presentation` l’impliquent.

- **S5d** : rotation des couloirs FA (`cs:102E..1080`) **active par défaut** avec le cycle original. Les modes de compatibilité ne l’ont qu’avec `--flipper-lane-rotation`.

- **S6a** : parties de **1 à 4 joueurs** (`--players N`, ou gauche/droite sur la ligne EP1 du launcher). Chaque joueur a son bloc d’état ; écrans SCORES pendant l’attente, puis GAME OVER et SCORES en fin de partie (aussi à un joueur) ; initiales demandées à chaque joueur qualifié. Effet DMD 5. Refusé au-dessus de 1 avec les modes de compatibilité.

- **S6b** : **P** = pause (bandeau dans le panneau, n’importe quelle touche reprend) ; **Échap/Q** = QUIT? [Y/N]. Y quitte après 18 assombrissements et propose les initiales si le score est qualifié ; N reprend au milieu de l’image interrompue ; B ajoute une bille, comme l’original. Manette : Back, Start, A = oui, B = non.

- **S7a** : introduction (fondu, défilement), textes d’aide, démo (`--demo`), nombre de billes et gravité (`--balls`, `--gravity`), touches T/M/S/Entrée, flèches de vue, et fenêtre originale 320×240 dont la vue vient des règles (`PresentationState::view`).

- **S8 à S14** : règles d’EP2, EP3, EP4, EP7, EP8, EP6 et EP5 (`--table N --game`), écrites à la main sur `src/game/table_rules.*`, bugs de l’original compris (liste à tenir à jour dans `docs/BUGS_ORIGINAUX.md`, demandée par l’utilisateur pour une éventuelle option de correction). Minuteries et bruits des effets de texte propres à EP3 et EP5 (`TableLayout::effect_timing`).

- **S15** : EP11 et la couche commune d’EP9 à EP13, génération plus récente. Les messages sont dans un panneau à points de 30 lignes en bas de l’écran, qui contient aussi le score ; chaque point a sa couleur ; il y a une troisième police (`AH=2`). Le bonus défile ligne par ligne pendant que la bille attend, et l’introduction fait le fondu et le défilement ensemble. `src/game/panel_dmd.*` bouge les points, `src/game/panel_rules.*` porte la boucle.

- **S16** : EP12 et EP13, sur des règles communes, `src/game/bumper_value_rules.*` (valeur des bumpers, verrous, tas de ferraille, multiball).

- **S17** : EP10 et EP9. EP9 a deux palettes de plus, une liste de lampes pendant que la bille attend, et un verrou de capteur par bille.

- **S18** : le menu PINBALL.EXE et la visionneuse d’aide ORDER.EXE. Code sans SDL dans `src/ui`, fichiers lus par `src/core` (`intro_file`, `menu_program`, `menu_state`, `help_file`, `text_screen`), hôte SDL dans `src/platform/menu_app.*` et `menu_keys.*`. C’est le mode par défaut, aussi pour PortMaster ; `--launcher` garde le launcher M5a. Scores et options dans `hiscore.pin` et `config.pin`, dossier `--saves`, copiés de `data/` la première fois.

- **S19** : deux défauts du port relevés en jouant à EP9. La gravité ajoutée sur les rampes d’EP9 à EP12 ne diminuait pas à chaque image (`gravity_decay_ip`), et l’image de repos du flipper droit d’EP9 et EP13 était rangée sous un troisième flipper (`sprites.cpp`, images prises par quatre). Détails et mesures dans `docs/VALIDATION.md`, section S19.

- **S20** : couleurs tournantes d’EP8 fausses jusqu’à la première bille perdue. L’anneau (`ds:5138`) est dans la palette de travail des fondus ; il suit maintenant leurs passes (`palette_raised`, `palette_dimmed`). Release 58/58 et sans SDL 37/37 ; Debug, AArch64 et paquet non refaits.

- **S21** : idées reprises des commits de The Incredible Machine. Mise à jour intégrée (`src/update`, `src/platform/updates.*`, accord demandé, `--offline`), version `dev` par défaut, journal écran/manette/son/durée des images, jaquette et capture PortMaster faites avec le port, job CI ASan/UBSan, paquet construit deux fois en CI, arrêt de `release.yml` sans tag `v*`. Corrige aussi les deux échecs de la CI (constante SDL 2.0.22 ; images comparées octet par octet). **Le tag `v0.0.0` reste à pousser par le mainteneur** pour activer les versions (`docs/RELEASING.md`). Détails dans `docs/VALIDATION.md`, section S21.

- **Suite** : essais par une personne (clavier, manette, son, console), puis les écarts qu’elle relèvera. Une option de correction des bugs originaux n’est à écrire que sur demande.

- **Objectif donné par l’utilisateur (29 décembre 2026)** : enchaîner les tranches jusqu’au jeu complet, sans demander entre chaque. Commit et push restent sur demande explicite.

- Validation S19 : **58/58 CTest Release**, **37/37 sans SDL**, **32/32 Python**, suites Debug vertes. Cross-build AArch64, inspection ELF et double paquet identique refaits (hashes dans `docs/VALIDATION.md`, section S19).

- Validation S7a, pour mémoire : **44/44 CTest Release**, **24/24 sans SDL**, **32/32 Python**, **146/146 physique**, **121/121 play**, **14/14 audio**, **17/17 sémantique**, **28/28 AL=1**, **24/24 AL=3**, **12/12 noyau**. Debug : play, physique et noyau verts. Réel : 37 messages F5, 2 hints armed, 120 messages multiball, 16 messages F9, 6 messages de cycle, 3 messages de scores et 47 657 ticks identiques aux oracles ; skip **77** vérifié. Anciens hashes inchangés avec `--legacy-dmd` ou `--legacy-ball-cycle` selon leur origine.

- Paquet S7a : voir section 5. Toujours pas de QEMU/console.

## 2. Contraintes non négociables

1. **Ne jamais exécuter les exécutables originaux.** Ils sont lus comme données uniquement. Pas de DOSBox, Unicorn ou backend MiniX86 dans le port distribué.
2. **Ne jamais committer ou packager** les EXE commerciaux, assets, saves, assets extraits, pseudocode REA/Ghidra, graphes extraits ou oracles dérivés.
3. `data/` est ignoré sauf `data/PUT_GAME_DATA_HERE.txt`. Les saves restent hors de `data/`.
4. Les tests synthétiques sont obligatoires. Les tests sur données réelles sont optionnels et doivent skipper avec le code **77** si les données légales sont absentes.
5. Les hashes de scénarios sont des **baselines de régression du port**, jamais des goldens d’exécution originale.
6. L’exactitude revendiquée se limite aux formats documentés et invariants locaux. Ne pas extrapoler une fidélité globale à partir de tests verts.
7. Conserver la couche `core → engine → game → ui → platform`, les ZIP reproductibles à allowlist exacte, les notices GPL et les Conventional Commits.
8. Travailler directement sur `master` par petites tranches vertes. **Aucun commit ou push sans demande explicite.** Répondre en français.
9. `libopenmpt 0.8.11`, 149 translation units de baseline, sans `NO_REVERB` ni `NO_PLUGINS`.
10. Le launcher M5a est **custom**, pas une reconstruction de `PINBALL.EXE`. Persistance dans `settings.json` et `highscores.json` versionnés. Le menu original (S18) garde ses propres `hiscore.pin` et `config.pin`, au format d’origine (`docs/FORMATS.md`).
11. Les tables non validées restent `data_only`. EP7 exige `flat_wall_only`. La rotation FA suit `ViewerOptions::lane_rotation()` : active par défaut, absente avec `--legacy-ball-cycle`, `--legacy-dmd` et `--no-presentation` sauf `--flipper-lane-rotation`, pour préserver les anciens bytes.
12. La persistance suppose des processus coopérents et une topologie stable, pas un attaquant local hostile. Sous Linux, la quarantaine exige `renameat2(RENAME_NOREPLACE)` ; pas de fallback `link()+unlink()`.
13. Ne jamais revendiquer « playable », « faithful », « byte-exact » ou « tested on hardware » sans preuves correspondantes.

Chemins d’analyse locaux à ne jamais committer :

- `C:\Users\sblon\AppData\Local\Temp\opencode\epic-pinball-analysis-v2`
- `C:\Users\sblon\AppData\Local\Temp\opencode\epic-pinball-upstream-hd`
- autres sorties de build/preuve sous `C:\Users\sblon\AppData\Local\Temp\opencode`

## 3. Architecture et organisation du dépôt

```text
src/core      formats, hashes, MZ/PCX, localisation des données
     ↓
src/engine    palettes, sprites, collision et décodeurs média
     ↓
src/game      physique, règles, tables, scores et sessions
     ↓
src/ui        menus et dialogues indépendants de SDL
     ↓
src/platform  fenêtre, entrées, audio, HTTP et processus SDL/OS
```

Répertoires utiles :

- `scenarios/` : entrées versionnées EP1/EP2/EP7/EP13.
- `tests/` : tests synthétiques obligatoires et intégrations réelles conditionnelles.
- `tools/native/` : CLI native `epic-physics`.
- `tools/portmaster/` : cross-build Zig, inspection ELF et packaging reproductible.
- `build/` : build Windows Release avec SDL.
- `build-nosdl-msvc/` : build Windows `EPIC_BUILD_SDL=OFF`.
- `build-portmaster/` : build AArch64 et `build-info.json`.
- `dist/` : ZIP et sidecar locaux, ignorés par Git.

Les données commerciales locales présentes dans `data/` ont servi aux tests réels, mais restent ignorées. Git ne doit exposer que le placeholder.

## 4. Travaux terminés

### Socle et autres tables

- **M0–M2c** : MZ/PCX/playfield/palette/sprite/SFX/PSM, hashes, viewer statique et loaders des 13 tables.
- **M2d/M2e** : sandboxes physiques bornés EP2 et EP13 avec scénarios déterministes et refus explicites.
- **M2f EP7** : provenance décodée et flat-wall headless sur opt-in explicite ; contacts, drains bornés et refus hors scope testés.

### EP1

- **M3a/M3b** : sensors/ramps/scoring partiels, lampes et présentation DMD statique.
- **M3c** : banque F2/F3/F4 de drop targets, lamps/score/objectifs et sweep borné.
- **M3d** : plafond du multiplicateur FA ; pas de message 1605 supplémentaire au plafond.
- **M3e** : entrée F6, `req_database | 4`, `bonus_power_ups` et effacement sur ball-end tilté.
- **M3f** : rotation FA opt-in, latch de release et ordre réel de `lampUpdate`.
- **M3g** : frontières FC/FD/FE — directions, réflexion, pitch, lockout/cooldown — sans changement de production.
- **M3h** : deux premières entrées ordinaires du right sink, timers/awards/eject et refus fail-closed des branches non implémentées.
- **M3i** : troisième entrée et suivantes avec ouverture effective de `gate0`.
- **M3j** : left kickback F8, hook `frame_timers` et fermeture de `gate0` à 120 frames avec les 24 pixels à `0xEB`.
- **M3k** : FB mode 0, `number_text` full-dword, award kicker `L25ae` et animation native de l’effet 9 avec son à 105 et expiration à 181.
- **S1a** : `Ep1GameState`, RNG skill-lane modulo 4 une fois par frame et incrément wrap de `game_running`, sans resets mode/timer/RNG inventés.
- **S1b** : opt-in constructeur `original_ball_cycle` désactivé par défaut, serve sur seuil vide décodé à chaque frame, `serve2`/`serve1` au bon countdown puis ball-loss simplifié différé ; retrait des billes au game over final.
- **S2** : routage F8 borné, left-hole timer 55/75/eject, middle diverter dans les deux sens, plan atomique de 14 pixels + outside E6, événements `audio_rate` et refus avant toute mutation de présentation.
- **S3a** : état physique player/global, right hole entry/hold/eject, `RightHolePlan` level0→complete→armed→ordinary, hints et awards 2/4/6 avec table live validée ; multiball 3/5/7 ajouté par S5a.
- **S3b** : complétion drop-bank prédite sans mutation, progression exactement armed==1 avec frontières old/new level 7, hint effet 8 et refus de sécurité level>7 avant base/présentation.
- **S4a0** : `Ep1DmdDataLayout` data-only pour adresses/comptes/géométries sélectionnées, tables signées et valeurs initiales, avec refus de bornes et préservation legacy ; aucun validateur sémantique ni effet strict activé.

### Audio et launcher

- **M4a/M4b1/M4b2** : quatre voix SFX, PSM offline et temps réel via libopenmpt, licences et packages. Preuve dummy historique : 1 024 frames non nulles, zéro erreur callback/queue. Ce n’est ni un listening test ni une garantie temps réel/fidélité.
- **M5a** : launcher custom, options et top-10 persistant ; écritures JSON atomiques, verrous par fichier, quarantaine et fusion multi-processus des scores.

### Invariants M3i/M3j/M3k/S1a/S1b/S2/S3/S4a0 à préserver

- Entrée right sink pour F6 avec `x` non signé `>= 220` ou F7 direct : chemin ordinaire pour `kicker_lit != 1`, chemin `L25ae` conditionné pour exactement 1.
- Ordre d’entrée : bits `req_basic_io | 4`, `req_ai | 4`, `req_ai2 | 4`, `req_database | 2` ; sound 11 ; compteurs `right_sink_count`, `bonus_ramps`, `sink_count_for_gate`.
- À partir du compteur 3 : **lamp 61 = 2**, `gate0.open = 1`, écriture des **24 pixels à `0x01`**, puis timer 80 et lamp 54 = 2. Décrément immédiat à 79 et hold.
- Les entrées suivantes répètent la séquence lamp/state/pixels.
- Timer 75 non tilté : sweep 10/0 à 14 000 Hz, toggle, message, +50 000 et un refresh, puis double décrément à 74. En tilt, award et toggle sont supprimés mais le double décrément demeure.
- Timer 40 : lamp 54 = 1, lamp 55 = 2, sound 11. Timer 0 : éjection `(247,232)`, vélocité `(-120,90)`, sound 11, lamp 55 = 1, lockout 15.
- Messages : toggle 1 → **1537** ; sinon `gate0.open == 1` → **1583**, toutes autres valeurs → **1561**. Cette comparaison est distincte de la routine de pixels, qui utilise zéro → `0xEB`, nonzero → `0x01`.
- L’effet 3 reste un diagnostic explicitement unsupported : le message précédent et son serial sont préservés. Sans présentation, ne pas fabriquer d’événement unsupported supplémentaire.
- Les 24 offsets utilisent les lignes bottom-half 166..173 converties en lignes complètes 366..373 : `full_offset = 64000 + raw_y * 320 + x`. Les littéraux full-linear indépendants sont dans `tests/ep1_test_access.h`.
- Les tests perturbent les pixels à `0x5A` et une sentinelle hors gate à `0x6B` pour prouver la réécriture à l’entrée suivante sans modification collatérale.
- Gate/state/pixels survivent au `ball_lost` ordinaire testé. `new_game` réinitialise l’état et restaure le buffer initial. **Ne pas supposer que l’art initial est déjà normalisé à `0xEB`.**
- `ClassicPhysics::write_ep1_collision_pixels` exige le scope EP1 validé, accepte au maximum 64 offsets et valide tout avant la première écriture : aucun write partiel sur erreur.
- Seule la branche kicker reste fail-closed. Les valeurs 1, 2 et 255 sont refusées avant mutation d’état, contexte, collision ou tilt de présentation.
- Le bug M3h d’écriture prématurée de `presentation_.tilted` est corrigé : un refus right-sink après filtres ne modifie plus le cache. Les autres chemins conservent leur ordre legacy.
- **M3j — entrée kickback** : writeback `vx=0`, `vy=-300`, lamp 59 = 2, lamp 61 = 1, cinq frames de flash, slot one-based 60, sound 3, lockout 15, `gate0.open=1`, pixels `0x01`, puis `gate_timer=120`. Le sink count, le score et le toggle ne changent pas.
- **M3j — F8** : comparaison signée de `y` (320 et -1 → left hole, 321 → kickback). `L27a6` n’écrit pas layer. Layer 0 tilté est refusé ; layer 1 tilté est accepté et conserve layer 1.
- **M3j — hook** : `RulesRuntime::frame_timers` est un no-op par défaut. EP1 l’appelle dans `ClassicPhysics::frame_logic` immédiatement après le decay d’extra-gravity et avant frameCounters/drain/plunger/nudge/`before_gravity`. Il tourne une fois par `run_frame`, pas par physics step. Ne pas le déplacer dans `before_gravity`.
- **M3j — fermeture** : timer 0 est un no-op. À la transition à zéro : sink count 0, lamp 61 = 1, `gate0.open=0`, puis les 24 pixels à `0xEB`. À 119 frames, aucune écriture. Score, right-sink count, bonus et toggle sont préservés.
- **M3j — resets/présentation** : ordinary et tilted ball ends préservent timer/gate/sink ; seuls les bonus documentés sont effacés en tilt. `new_game` réinitialise timer/état et restaure le buffer initial. Le write de fermeture précède le restore `EP1.lamp_flash` dans la même frame.
- **M3k — FB** : seul `mode == 0` est accepté. Le préfixe écrit `kicker_lit=1`, `req_ai2 | 0x10`, sweep 13/10 à 16000, `bonus_left_lanes++`, lamp 7 = 3, message 910/AX 1/DI 3840 et lockout 15, sans score. Tout autre mode est refusé avant le préfixe et avant l’écriture du tilt de présentation. `bonus_left_lanes` est préservé sur ball-end ordinaire et effacé en tilt ; ne pas inventer de reset nouvelle partie non prouvé.
- **M3k — capacités right sink** : tout `kicker_lit != 1` conserve le chemin ordinaire et préserve sa valeur. Exactement `kicker_lit == 1` n’est accepté que si le buffer `number_text`, l’effet 9 et le message final sont valides ; les capacités absentes sont refusées avant toute entrée ou écriture de tilt. Le chemin sans présentation refuse donc explicitement l’award à exactement 1.
- **M3k — award** : sweep 10/0 à 14000, clear du flag, lamp 7 = 1, `bumper_value += 30000` avec wrap dword, six espaces explicites à `0x09AA..0x09AF`, `number_text` à 2471, message 2455/AX 9/DI 320, sweep 13/0 à 18000. Aucun score/refresh direct ; le prochain bumper utilise la nouvelle valeur.
- **M3k — number_text** : dword non signé complet. Chiffres à `buffer+1…buffer+10`, positions non significatives inchangées, unité toujours écrite et terminateur à `buffer+12`. L’événement `number_text` conserve valeur et adresse. Ne pas remplacer ce primitif par un formatage supposé.
- **M3k — effet 9** : compteur initial 1, aucun mouvement avant 100, +4 par frame de 100 à 180, words 16 bits avec wrap, mort définitive quand `offset % 320 >= 315`, son 14 uniquement à 105 et expiration à 181. Le renderer applique le mouvement après les textes appendus. Les autres effets restent refusés.
- **S1a — ordre/scopes** : `frame_counters` incrément le RNG modulo 4 après `frame_timers` et avant lockout/cooldown/drain. `new_game` fait `game_running = wrap16(game_running + 1)` et préserve mode/timers/RNG ; les resets power/skill établis restent inchangés.
- **S1b — défaut** : les constructeurs de bibliothèque gardent `original_ball_cycle=false` : ancienne condition `any_drained && all_empty`, ball-loss/serve immédiat et anciens hashes. Depuis S5c, les deux exécutables passent `ViewerOptions::original_ball_cycle()`, vrai par défaut.
- **S1b — drain/serve** : un slot drainé ne termine pas la balle si un autre reste actif. En opt-in, le seuil décodé `serve_when_empty` est évalué à chaque frame, même sans nouvelle drain. Cinq slots vides servent `(284,336)`, delay 7 puis 6 après le plunger de la même frame ; les accumulateurs sont préservés.
- **S1b — countdown** : à 2, sound 5 (`EP1.serve2`). À 1, si mode 4, **lamp 20=1 puis lamp 19=3** (`cs:0AE1` puis `0AE6`), puis clear seconds/frame/mode. Depuis S5c, `ball_end` tourne à 1 dans le cycle original ; la frame 1→0 ne le duplique pas.
- **S1b — game over/hold** : la dernière balle retire tous les slots déjà servis et `serve_drained` refuse tout nouveau serve après game over. Trois cycles synthétiques vérifient un ball-loss par cycle. Un drain pendant un hold right-sink préserve timer/count/objectif à travers le ball-loss différé ; le hold suivant passe de 79 à 78.
- **S1b — limite** : levée par S5c pour un joueur et par S6a pour 2 à 4 joueurs.
- **S2 — routage** : `uint16(x) >= 145` reste right hole/S3 ; sinon `int16(x) <= 50` split signé y≤320 left hole / y>320 kickback ; x=51..144 est le diverter. Layer 1 tilté accepte F8, layer 0 tilté le refuse. Right hole ne doit pas exiger le plan diverter.
- **S2 — left hole** : entrée sound 11 puis timer 80/lamp 58=2. Timer 55 : sound 11, lamps 58=1/53=2/57=2/60=2, state=1, 15 écritures à 0 puis 55→54. Timer 75 award ou bypass tilt avec 75→74. Eject 1→0 : writeback, `(178,150)`, `(-65,170)`, sound 11, lamp 53=1, lockout 15. Pas de réécriture à 54→53.
- **S2 — middle diverter** : `audio_rate=22000` puis sound 10/rate 22000, XOR state, lamps **60 puis 57** à new+1, lockout 20, puis stores. Old 0→new 1 écrit `0x01` ; old 1→new 0 écrit `0xC0`. Aucun layer/timer/score/message/writeback inventé. Le mixer ne submit que le sound apparié, une fois à 22000 Hz.
- **S2 — plan/offsets** : 14 offsets `65000,65001,65002,65320,65321,65322,65640,65641,65642,64365,64046`, outside, puis `64685,64366,64047`. `make` exige exactement 14 offsets et la cible `graphics_bit_reverse_e6` ; tout autre enum est refusé. Le commit validé est non throwant et écrit toujours l’outside. Outside = graphics bit-reverse E6, DS graphique `0x04EF`, half-aware key 129263 ; raw 65263 ne doit jamais aliaser `(303,203)`. Plan non-owning à commit immédiat tant que le moteur est vivant et non déplacé.
- **S2 — refus/reset** : outside indisponible, cible/state/count invalides refusés avant contexte, layer, timers, score, lampes, pixels, lockout/cooldown et tilt cached. Seule la diagnostic unsupported change. Outside initial `0x67` = valeur d’initialisation statique seulement ; il est délibérément préservé par reset port sans prétendre à la politique originale. AH direct non nul et consommateurs/reset live inconnus restent hors scope. Journal de test désactivé par défaut et réinitialisé explicitement.
- **S3a — entry/timer** : `req_database|=1`, word `bonus_phys_holes++`, sound 11, byte `right_hole_count++`, timer 50/lamp 55=2 puis 49. Hold writeback/v=0/lockout 1 ; eject `(239,236)`, `(-190,90)`, sound 11/lamp 55=1/lockout 15. Preflight timer 0 ou ≥46 ; 47 refuse, 45 hold post-action, 1 eject. Actions rejoignent 45→44.
- **S3a — branches** : ordre exact level 0 → `phys_complete==1` → `phys_armed!=0` → ordinary. Ne jamais réintroduire un gate amont complete>1/level>7 : les messages fixes complete/armed restent sûrs pour ces états poked. Level 0 initialise armed/level 1/step 0/lamp 10=3/lamps 13..17=1/message 1484 AX9 DI640/sound 10 sans score. Complete 2055 AX3 et armed 1458 AX8 avec sweep 7/rate 9000.
- **S3a — ordinary/refus** : seuls levels 2/4/6 : sweep 7/rate 9000, armed=1, lamp `40+level`=2, message live/AX257/DI3200, +5M et un refresh. Table `0x06D9+2*(level-2)` et texte/effet validés avant mutation ; sans présentation, constantes DS initiales explicitement diagnostiques. Ordinary 1/>7 = `right_hole.state` ; ordinary 3/5/7 = `right_hole.multiball` avant entry/tilt/score/slots/mode. Persistance ordinaire timer/count/bonus = politique simplifiée du port ; tilt L33b0 clear bonus prouvé.
- **S3b — complétion/progression** : preflight = cible existe et `!=1`, tous les autres `!=0`, exactement comme après set à 1. Seul armed==1 && level>7 && completing est refusé avant base/tilt, comme politique de sécurité du port, pas comportement original. Already-down==1 retourne lockout 1 même si les autres sont nonzero ; armed 0/2 et non-completing restent base.
- **S3b — armed** : exactement armed==1 clear armed avant test level. Old≥7 : pas d’incrément/step/lamps/message. Old<7 : level++, step=0, lamps 13..17=1 ; new≥7 : pas de lamp 47/message ; sinon lamp `40+new`=3 puis message 881/AX8/DI3840 avant refresh/sound 1/lockout 15. Base +1M seulement et bits req préservés. Effet 8 unsupported préserve MessageRef et contrôles DS.
- **S3 — acceptation** : 1 020 000/level 2 → 6 020 000/armed → 7 040 000/level 3 ; puis, depuis S5a, 12 040 000 et mode 1 au right hole level 3. Payout et endOfTurn restent hors de cette tranche.
- **S4a0 — contrat data-only** : `Ep1DmdDataLayout` décode adresses/comptes/géométries sélectionnés, 50 vélocités et 35 waves signés plus valeurs initiales DS/objet. Il ne valide ni sémantique complète, ni routines primaires, ni timing/DAC/kill, ni contenu de fonte et n’accorde aucune capacité stricte. Tout mismatch de données supportées retourne `nullopt` ; `FormatError` est contenu. Un validateur sémantique complet séparé est obligatoire avant tout effet/F5. Ne pas renommer ce socle en capacité validée.

## 5. État Git et artefacts

État constaté après S7a :

```text
## No commits yet on master...origin/master [gone]
```

- Tous les fichiers sont encore untracked, y compris le présent `handoff.md`.
- **Aucun commit et aucun push n’ont été effectués.**
- `git status --short --untracked-files=all -- data` ne montre que `?? data/PUT_GAME_DATA_HERE.txt`.

Artefact courant (S19) :

- `dist/epic-pinball-wip.zip`
- **1 840 357 bytes**, **27 fichiers + 4 répertoires**, 13 licences prévues.
- Deux packaging consécutifs identiques.
- SHA-256 : `fc4981260e454a136ab1f3781eaa95710fda94e84a70b11aee0e2f486c85a3ef`.
- Sidecar, `docs/VALIDATION.md` et le présent handoff alignés sur ce hash.

Inspection ELF courante :

| Binaire | Taille | SHA-256 | Propriétés |
| --- | ---: | --- | --- |
| `epic-pinball` | 3 219 064 | `6e08a286639a52ca42d3da9cf9f098c3f4bd29878f9f745c349fe489fe3e522a` | AArch64, stripped, RPATH/RUNPATH vides, SDL2/libm/libc/libpthread/libdl, glibc max 2.27 |
| `epic-data` | 533 784 | `3689d649347ed05fdb494867208e78014bff67b150bbc4da1ae0ba0e1d5db10b` | AArch64, stripped, RPATH/RUNPATH vides, pas de SDL, glibc max 2.17 |

Le paquet reste **WIP/expérimental** : aucun QEMU, exécution AArch64, essai console ou acceptation officielle de PortMaster.

## 6. Validation et hashes

Résultats S4a/S4b0 :

| Suite | Résultat |
| --- | ---: |
| Tests physique/règles | **112/112** |
| Tests play | **69/69** |
| Tests sémantiques DMD | **17/17** |
| Tests audio | **14/14** |
| CTest Release | **32/32** |
| CTest `EPIC_BUILD_SDL=OFF` | **18/18** |
| Tests Python | **32/32** |
| Intégration réelle F5/DMD et parité CLI | Réussies, anciens hashes préservés |
| Revues F5 et validateur | Frontières et contrats corrigés ; aucun bloqueur restant |

Principaux invariants à ne pas casser lors de changements partagés. Les traces EP1 avec présentation se reproduisent désormais **avec `--legacy-dmd`** :

| Scope | SHA-256 |
| --- | --- |
| EP1 legacy physics-only | `2a49fe195002ece38262013003597ad24d6255081d296e79d509d8280d6b9d66` |
| EP2 | `1c9d1b4eb5583cd1f52ae0dbd21125682860707d5a8a8e8289f85bd05e8366b9` |
| EP13 | `9ecb7e255c814fc673f2712addaf553bc8b7753b1700b88cb8dd73ff2aa20384` |
| EP7 normalisé LF | `e2e982293e9b36700061d634e246b4f75c1e37dbccd222c495f767099f3f285b` |
| EP7 brut Windows CRLF | `dffe7d4aa4d01092ebf5fa51bcba18589d628ed5de96e815853ee858215f2871` |
| FA M3a | `d09522d0f97c885d487666b4754dd56067ea502e8f3b6c4a56bac006d1c6ccbc` |
| FA M3b | `608a976624e77a507767e9d5dce029fb73377474056993329850ad18a93fb1e7` |
| M3f default-off game | `76981af2b9a299b839c11464e740a9c999232c650551c18c975978e5ccb1bfc9` |
| S4d défaut strict, trace | `093c7e42f8d4447c44aac50178ffc1414a2398cb34a5de56986bd899ab6623aa` |
| S4d défaut strict, BMP | `fec326e5f56b6b2cb70a183ae11bada6f05c43773450701eac86af688f3c2d13` |
| S4e balayage FB, WAV SFX | `2be8e2b0ec27c82b24de1e71e69ee23f74ea9878ebce2f23f73a02ce34ef556e` |
| M3f opt-in game | `98db252c38752c9014aba3bd2de8da199e9717491f6b89855b26c64988aa09af` |
| Right-sink première entrée, trace | `ba2e66042a276836582b948e78abcf00fd105f7896aa9ad68d1bdfe26d36d3ba` |
| Right-sink première entrée, BMP | `434e8fe1cddce0f97545645a39493f1dde25f2d25562fa03e30cab00355b8aba` |
| Right-sink `--no-presentation`, trace | `bb27c5f1d6d824e1600542f7233d8799571293b377de3a4c6847e294c3646b1a` |
| Right-sink `--no-presentation`, BMP | `2af718a17d29fc96f93a99be64fe966ac895439b2ebfb63dd41788862aa58f54` |
| M3j kickback, trace | `b187f383adc5c8e9627802fe8558e563397f2c95a59e61ebde3d8381e8702ff9` |
| M3j kickback, BMP | `853dcbfb86e18fd0e7660849e14d00079b5df9937877f2863549df1ed8db0649` |
| M3j kickback `--no-presentation`, trace | `b51d1d64c650226fdfad64b62280657feec14bf4452cd19b19e79eb2fef1f355` |
| M3j kickback `--no-presentation`, BMP | `570329e45b21683fa8c3dd01950d87ed1efae731589d7f15c8d453bfb9c18284` |
| M3k FB, trace | `8e611d6ebf96d7e7b0a563b36422d6125542628ac0bb8ea2eef1c8c77d0f796c` |
| M3k FB, BMP | `43fbd42dfa988590a65127791e880bca26f327a81ec25ce0359ffb40c6e4ed5e` |
| M3k FB `--no-presentation`, trace | `9e685edae1759d5c09e74386a56d91fc2e55b498eabfc21aab93c1c4e320b6e8` |
| M3k FB `--no-presentation`, BMP | `b1e536630cd1d277337bf9129e2b19484bc5ab2da5b828fc512e3b5339f01ad7` |

La liste historique complète est dans `docs/VALIDATION.md`. Les vérifications third/fourth-entry M3i, kickback/close M3j et FB/award M3k sont des invariants du port : **aucun golden pre-M3i/M3j/M3k ou d’exécution originale n’existe pour ces séquences**.

## 7. Limites et validations manquantes

- EP1 : seuls les effets DMD 4, 7 et 10 et les touches de développeur manquent encore.
- Avec `--legacy-dmd`, les effets DMD 3, 8 et 11 restent explicitement unsupported et le double jackpot F5 du mode 2 est refusé. L’award `L25ae` n’est accepté qu’avec `number_text` et l’effet 9 ; le chemin sans présentation le refuse. Les écritures diverter S2 réussies ne produisent plus de faux diagnostic unsupported.
- S2 ne modélise pas un AH direct non nul ni les consommateurs/reset live de la graphics table. La préservation de l’outside lors des resets est une politique du port, pas une preuve originale.
- La persistance ordinaire right-hole et le refus armed level>7 sont des politiques explicites du port. Avec `--legacy-dmd`, les effets 3/8 préservent le message précédent sans être affichés ; les changements externes d’état/DS pendant un hold ne sont pas transactionnels.
- **S5c** : l’appui sur le lanceur ou Espace à PRESS ENTER est un ajout du port. Pas de partie humaine, d’écoute ni de comparaison avec l’original exécuté.
- Le renderer VGA complet et les effets DMD 4, 7 et 10 restent à reconstruire. Avec `--legacy-dmd`, l’effet 1 reste une approximation statique et F5 s’arrête au dispatch 66.
- **S4c** : l’accord avec les oracles n’est pas un accord avec l’original exécuté, tous viennent du même désassemblage. Scratch et fade reprennent leur valeur initiale à chaque nouvelle partie. Après expiration, le DAC 255 revient à la palette de table.
- **S4d, cellule 6/7 S=16** : `0x0EE27840` = 249 722 944 est créditée telle quelle, comme `cs:230D..2319`. **Décision utilisateur : faire à l’identique de l’original** ; ne pas la « réparer » ni la refuser.
- **S4d** : l’effet 8 est vérifié par tests (forme fermée et textes réels), pas par inspection visuelle d’une image. Le launcher ne propose pas `--legacy-dmd`.
- **S4e** : pas d’écoute ni de comparaison avec l’original exécuté. La rampe `0x0AE5` est arrivée avec S5b.
- **S5a** : aucun scénario CLI n’atteint un multiball, donc pas de hash app/natif dédié ; tests unitaires et intégration réelle seulement. Pas de partie humaine.
- **S6b** : les touches de développeur F1 (paramètres physiques) et F9 (mesure vidéo) de l’écran QUIT? sont volontairement absentes. La boucle fenêtrée est testée avec le pilote SDL factice, pas avec une vraie manette ni par une personne.
- **S6a** : le choix du nombre de joueurs est une interface du port, pas le menu original. Un écran SCORES de plus de 1350 mots serait refusé (scores d’au moins dix chiffres). Aucune bille rejouée dans les parties scriptées réelles : TRY AGAIN à plusieurs n’est couvert qu’en synthétique. Pas de partie humaine ni de comparaison avec l’original exécuté.
- La capacité stricte commune est une politique conservative du port : **1350 mots uint16 total, gardes comprises, refus à 1351**. Les bornes raw 1354, delay-only 1353 et restauration conditionnelle 1351 sont documentées séparément dans `src/game/ep1_strict_dmd_capacity.h`. La propriété exclusive des régions de restauration et le pire cas de records modifiés ne sont pas prouvés ; il n’existe ni modèle de writer/canaries ni run UBSan.
- Les autres tables nécessitent leurs propres capacités, règles et collision edits ; ne pas leur substituer le comportement EP1.
- **S18** : le texte shareware (moins de quatre tables) n’a jamais été exécuté, faute de données. La dissolution entre pages d’aide dure 35 images, choix du port. SLOW PC est gardé sans effet.
- Pas de session humaine fenêtre/manette, de partie complète, d’écoute audio approfondie, de run Linux desktop, d’AArch64/QEMU ou de console physique.
- Trois cas de symlinks Windows sont skippés faute de privilège.
- Power-loss durability, injection de fautes close/rename, stress Windows de lecteurs concurrents et persistance cross-player restent non validés.
- Le drain pendant un hold right-sink est couvert synthétiquement, pas encore par une intégration sur données réelles. Les autres holds, le drain layer-1 et le changement de joueur ne sont pas validés.
- Les callbacks audio dummy ne prouvent ni fidélité MASI ni absence de glitches temps réel.

## 8. Fichiers clés

| Fichier | Rôle |
| --- | --- |
| `src/game/ep1_rules.cpp` / `.h` | Handlers EP1, état joueur/runtime, right sink, table gate0 et helpers de refus/messages |
| `src/game/ep1_dmd_data.cpp` / `.h` | Décodage data-only des layouts/tables DMD, sans capacités strictes ni consommation runtime |
| `src/game/ep1_dmd_kernel.cpp` / `.h` | Noyau DMD strict de production : fontes, appends, effets 1/3/8/9, plot commun ; copiable pour les préflights |
| `tests/ep1_dmd_kernel_oracle.h`, `ep1_dmd_kernel_tests.cpp`, `ep1_dmd_kernel_real_main.cpp` | Différentiel noyau contre runners et rendu historique, synthétique et réel (skip 77) |
| `src/game/ep1_sound.cpp` / `.h`, `tests/ep1_sound_tests.cpp` | File sonore, délai, fréquence live et balayages EP1 |
| `src/game/ep1_dmd_semantics.cpp` / `.h` | Validateur sémantique borné compilé uniquement pour les tests, absent de la production |
| `src/game/ep1_strict_al1.*`, `ep1_strict_al3.*` | Runners natifs stricts test-only ; raw/shown, mouvement/delay, gardes et refus atomiques, absents de `epic_game` |
| `src/game/ep1_strict_dmd_capacity.h` | Arithmetic raw/delay/restauration et politique commune conservative 1350/1351, partagée par le noyau et les runners |
| `src/game/classic_physics.cpp` / `.h` | Physique, scan, resets, `write_ep1_collision_pixels`, plan diverter atomique et outside E6 |
| `src/game/rules.cpp` / `.h` | `SensorContext`, événements dont `audio_rate`, présentation et hooks de frame |
| `src/platform/play_sandbox.cpp`, `sdl_app.cpp`, `viewer_options.cpp` | Sessions, propagation des options, CLIs et libellés WIP |
| `tools/native/epic_physics.cpp` | CLI native et politiques de scope |
| `tests/ep1_rules_tests.cpp` | Tests synthétiques des règles et timers |
| `tests/ep1_presentation_tests.cpp` | Messages, lampes et refus de présentation |
| `tests/ep1_dmd_data_tests.cpp` | Fixtures MZ/DS cohérents, mutations de données, troncature et préservation legacy |
| `tests/ep1_dmd_semantics_tests.cpp`, `ep1_dmd_semantics_real_main.cpp` | Mutations sémantiques/prefixes/relocations, tables de fontes littérales et validation réelle skip 77 |
| `tests/ep1_strict_al1_tests.cpp`, `ep1_strict_al1_real_main.cpp` | **28/28** synthèse Release/Debug et mouvement réel complet, skip 77 |
| `tests/ep1_strict_al3_tests.cpp`, `ep1_strict_al3_real_main.cpp` | **24/24** synthèse Release/Debug, plot mot 1, capacité/groupe 192 et 140 ticks réels, skip 77 |
| `tests/ep1_game_integration_main.cpp` | Intégration réelle, perturbations du gate et parité CLI |
| `tests/ep1_test_access.h` | Accès de test étroit et littéraux indépendants des 24 offsets |
| `tests/physics_tests.cpp` | Gardes de scope/bounds/all-or-nothing, cible invalide et journal des 15 stores |
| `README.md` | Statut courant, utilisation et hash du paquet |
| `docs/VALIDATION.md` | Preuves détaillées, hashes et limites |
| `docs/DEVELOPPEMENT.md` | Architecture et état des tranches |
| `tools/portmaster/` | Build AArch64, inspection ELF et packaging |

Preuves statiques locales à relire sans les committer :

- `C:\Users\sblon\AppData\Local\Temp\opencode\epic-pinball-analysis-v2\extracted\tables\EP1\rules.json`
- `C:\Users\sblon\AppData\Local\Temp\opencode\epic-pinball-analysis-v2\extracted\tables\EP1\collision.json`

## 9. Prochaine tranche recommandée

### S1 — Drain/serve et scopes d’état (terminé, borné)

S1a/S1b portent le temps de drain et de serve ; S5c a ajouté la fin de bille et l’a rendue active par défaut. Les trois bloqueurs de la première revue et leurs tests de régression sont documentés dans `docs/VALIDATION.md`.

### S2 — Diverter et edits pixels (terminé)

S2 est validé avec revues et paquet reproductible. Préserver le plan atomique, les sentinelles pré-écriture, le journal first-11/outside/final-3, le mapping `01/C0`, le scan AH=0 et les refus avant tilt cached. Les détails et limites sont dans les invariants ci-dessus et `docs/VALIDATION.md`.

### S3 — Right hole et progression armée sans multiball (terminé)

S3a/S3b sont validés par revue combinée et packagés ensemble. Préserver l’ordre level0→complete→armed→ordinary, les refus atomiques, la complétion drop-bank et les frontières old/new level 7. Les politiques simplifiées de reset et le refus de sécurité level>7 doivent rester documentés comme telles.

### S4a0 — DMD data-only (terminé)

Le décodeur `Ep1DmdDataLayout` est validé et packagé comme socle de données sélectionné, avec tests indépendants et préservation legacy. Il ne valide pas les routines et ne doit pas être présenté comme un validateur sémantique ou une capacité stricte.

### S4a — F5 borné entry/timer 35/eject (terminé)

Le slice borné est implémenté et testé : entrée à timer 0 y compris sans présentation, countdown, timer 35 et eject post-action. Seul le dispatch partant de 66 est refusé avant decrement/tilt ; 67–70 continuent et 65 est post-action. Une entrée naturelle s’arrête à 66, les branches inférieures utilisent l’état de test et les effets d’entrée persistent sans rollback. Aucun award/hint timer 65 n’est activé.

### S4b0 — Validateur sémantique DMD test-only (terminé)

`validate_ep1_dmd_semantics` couvre les routines revues avec **17/17** tests et une cible réelle reproductible (skip 77 si les données sont absentes). Les deux cibles `epic-dmd-semantics-tests` et `epic-dmd-semantics-real-data-tests` compilent le décodeur et lient uniquement `epic::core` ; il est absent d’`epic_game`, des binaires du jeu et du paquet (`semantic_entries=[]`). Contrat : équivalences à longueur fixe, ES/F3 bornés, DS d’entrée et 11 relocations exactes avec empreinte de deux octets y compris `code_base-1`. Limites : routine son complète et callees hors plage non validés récursivement, mémoire relogée/pointeurs dynamiques/contenus de fontes non prouvés, identité fournie par le hash du test réel.

### S4b1 — Runners stricts et TextRef (terminé, borné à l’infrastructure)

- **Runners test-only** : AL=1 **28/28** et AL=3 **24/24** en Release et Debug, tests réels verts et skip 77 vérifié. Raw/shown, start/append différé, trois gardes, scratch/fade/delay, atomicité et isolation production sont couverts. La revue AL=3 a corrigé le plot du mot 1 : vivant dans le brut, exclu de l’image partagée.
- **TextRef** : **87/87** tests play Release/Debug. Persistance par serial/`after_renders` (premier ordinal éligible = `k+1`), clear sur remplacement/expiration/reset, instantané des octets, capacité 16, refus atomiques et rendu répété pur. Les régressions DS zero sensor-time et main vide sont rouges puis vertes. À cette étape il n’existait **aucun producteur production** (F5 en est un depuis S4c) et cette infrastructure ne suffisait pas à rendre le renderer strict.
- **Capacité commune** : politique conservative **1350 mots total gardes comprises, refus à 1351**, partagée par les deux runners dans `ep1_strict_dmd_capacity.h`. Les bornes raw 1354, delay-only 1353/1354 et restauration conditionnelle 1351/1352 restent distinctes. Propriété des régions et writer/canaries non prouvés.

### S4c/S4d — Noyau DMD de production et F5 timer 65 (terminé, actif par défaut)

Invariants à préserver :

- **Aucun fallback** : en strict, le rendu ne lit que `PresentationState::strict_dmd`, et la construction échoue si les données du noyau manquent. Ce champ n’est tracé que lorsqu’il est engagé, donc les traces `--legacy-dmd` ne changent pas. Les constructeurs de bibliothèque gardent `strict_dmd=false` ; les deux exécutables passent le choix explicitement.
- **Préflight sur copie** : `test_hole_plan` prouve textes, table et nombre sur des copies du DS et du noyau au dispatch 66, avant decrement et tilt. `test_hole_action` ne doit plus pouvoir échouer.
- **Ordre award** : sweep 13/0/10000, patch `ptr+6`, message, lampe `13+S/4`, score, dix espaces, number_text `0x5875`, append `cs:5926`, refresh, puis S+=4 si S<16. L’action rejoint `cs:21E6` : 66→64 dans le même dispatch.
- **Priorité** : mode 2, puis niveau 0, puis award. `phys_level` n’est jamais réécrit par le clamp à 7.
- **Effet 8** : le test de colonne suit la soustraction ; les colonnes 0..3 passent donc en fin de ligne précédente au lieu de mourir.
- `start`/`append` ne changent jamais l’image affichée ; seul `tick` la remplace.

### S4e — File sonore, fréquence live et balayages (terminé)

Invariants à préserver :

- **Demandes ≠ sons joués** : les événements `audio*` des traces sont les demandes des handlers. Les sons réels passent par `RulesRuntime::take_sound_plays` puis `StepReport::sound_plays`, hors trace.
- `Ep1SoundDriver::tick` tourne dans `frame_counters`, avant le RNG `cs:09DC` : un son demandé pendant une frame s’entend au plus tôt à la suivante.
- Le délai ne décroît que si un son attend, et le compteur descendant est un octet (blocage au-delà de 255 frames). Ce sont des comportements de l’original, pas des bugs à corriger.
- `reset()` ne remet pas l’état sonore à zéro : l’original le garde d’une partie à l’autre.
- `log_audio` sans fréquence met en file, avec fréquence joue une fois ; `log_audio_sweep` exige un sens.

### S5a — Multiballs du right hole (terminé)

Invariants à préserver :

- Les départs écrivent **toujours les slots 0/1 (et 2)**, quelle que soit la bille dans le trou, et jamais la couche ni les accumulateurs.
- Levels 3/5 : retour **sans writeback**, sinon la copie de travail écrase les positions de lancement. Level 7 : la bille reste tenue, puis éjection normale.
- `mode_timer` passe après les décréments de cooldown et avant `drain_check` : une frame de perte compte encore une frame d’horloge.
- Toute bille perdue termine le mode 1, pas le mode 2. Le compte de billes ne baisse que table vide.
- Une bille posée à la main en **couche 1** dans le trou traverse le mur au lancement : poser les billes de test en couche 0, comme en jeu.

### S5b — Objectifs des rampes F9 (terminé)

Invariants à préserver :

- Le bit de rampe est posé **avant** le test de l’objectif, dans les trois masques à la fois. Les tests sont des égalités exactes.
- `mode_frame` part de −40, −50 ou −30 : la première seconde est plus longue. Ce n’est pas un bug.
- Super jackpot : ni compteur de rampes, ni lockout 35 (15 seulement).
- Rampe d’activation `0x0AE5` : elle annule les balayages à chaque frame, mais garde la fréquence qu’ils ont écrite.
- Ordre message → score/nombre → ligne ajoutée. Un message refusé ne reçoit jamais de seconde ligne (`begin_message`/`append_line`).
- La zone F9 centrale (75..280) n’a aucun pixel sur la vraie table : branche testée en synthétique seulement.

### S5c — Bonus et fin de bille (terminé)

Invariants à préserver :

- `ball_end` tourne à `serve_delay == 1`, bille déjà resservie. Une partie commence avec la bille posée et un délai nul : jamais de fin de bille avant la première.
- Les compteurs de bonus et `millions_count` sont effacés **au lancement**, seulement si la palette est assombrie, ou en tilt. Les effacer en fin de bille serait faux.
- Pendant PRESS ENTER, `simulation_paused()` fige billes, flippers, horloges et lampes ; seul le noyau DMD avance. Depuis S6a, `game_over` n’arrive qu’après la réponse à SCORES.
- Le lanceur doit être relâché puis pressé (`continue_armed_`) ; Entrée est testée en niveau, comme l’original.
- `SHOOT AGAIN` est du code mort : `0x5885` n’est jamais mis à 1. Ne pas inventer de bille supplémentaire.
- Une bille lancée pendant le countdown saute sa fin de bille jusqu’au prochain passage dans le couloir : comportement du code original, pas un bug.
- La restauration de palette au lancement écrit aussi l’index 255 (gris 41) : le texte de lancement d’une bille suivante est plus sombre.

### S5d — Rotation FA par défaut (terminé)

Invariants à préserver :

- Les deux flippers tournent dans le même sens, une fois par appui, et le verrou n’est levé que quand les deux sont relâchés. L’inclinaison n’y change rien.
- La lampe d’objectif garde sa place ; le premier couloir touché l’annule, quel qu’il soit (`cs:1F8E`).
- Les constructeurs de bibliothèque gardent la rotation désactivée ; les programmes passent `lane_rotation()`.

### S6a — Parties de 2 à 4 joueurs (terminé)

Invariants à préserver :

- `switch_player` échange tout le bloc `5A6C..5ADF`. Rien d’autre ne suit le joueur, sauf les pixels de gate0, réécrits **au lancement** (`cs:0BB1`). Les pixels du diverter restent ceux du joueur précédent : comportement original, ne pas le « réparer ».
- L’horloge d’attente repart à **150** à chaque fin de bille ; SCORES à 300, bonus à 600. Le second écran de bonus utilise le multiplicateur du joueur suivant, comme l’original.
- TRY AGAIN garde le joueur et ne met pas à jour le dernier joueur (`[0339]`).
- `balls_remaining` ne baisse qu’à la fin du tour de table.
- Fin de partie : PRESS ENTER, cinq assombrissements, GAME OVER (touche relâchée, puis 410 frames ou une touche), SCORES (touche pressée puis relâchée), puis `game_over`. Un scénario sans aucune touche reste donc sur SCORES.
- Dans un scénario, une nouvelle partie démarre à l’appui suivant et le numéro `frame` des traces repart de zéro.

### S6b — Pause et écran QUIT? (terminé)

Invariants à préserver :

- P est lu **avant** les secousses (`cs:0DCB`), Échap/Q **après** (`cs:0E8A`). La reprise exécute le reste de la même image : `take_resume_point()` dans `ClassicPhysics::frame_logic`. Une partie interrompue doit rester identique à la même partie sans interruption.
- Pendant P, aucun tick DMD ; pendant QUIT?, un tick par image. Après N, deux images sans texte.
- `FrameInput::key` est le **dernier événement clavier** (`cs:029B`) : la touche à l’appui, `none` après n’importe quel relâchement. Ne pas y substituer les bits tenus.
- Avec une bille inclinée, la fin de pause met `mode` à 0 et laisse le panneau vide : comportement original.
- Quitter ne montre pas GAME OVER et assombrit aussi la couleur 255, contrairement à une fin de partie.
- Une répétition clavier ne tape pas dans la saisie des initiales (le Y encore enfoncé).

### Prochaine tranche recommandée

1. Moteur de règles commun aux tables (boucle principale, fin de bille, messages, panneau : 60 à 95 % de code identique à EP1), puis EP2 et les autres tables une par une. Les graphes locaux `extracted/tables/EPn/rules.json` servent d’oracle différentiel, jamais commité.

Règle de décision donnée par l’utilisateur (29 décembre 2026) : en cas de doute, faire **à l’identique de l’original**. Aucune décision en attente.

## 10. Commandes de reprise

Sous PowerShell, depuis `C:\git\games\epic-pinball-recomp` :

```powershell
cmake --build build --config Release -j 2
ctest --test-dir build -C Release --output-on-failure -j 2
.\build\Release\epic-physics-tests.exe
.\build\Release\epic-play-tests.exe
.\build\Release\epic-dmd-kernel-tests.exe
.\build\Release\epic-dmd-kernel-real-data-tests.exe --data data
.\build\Release\epic-strict-al1-tests.exe
.\build\Release\epic-strict-al3-tests.exe
.\build\Release\epic-strict-al1-real-data-tests.exe --data data
.\build\Release\epic-strict-al3-real-data-tests.exe --data data

.\build\Release\epic-ep1-game-integration-tests.exe --mode parity --data data --pinball .\build\Release\epic-pinball.exe --physics .\build\Release\epic-physics.exe

cmake --build build-nosdl-msvc --config Release -j 2
ctest --test-dir build-nosdl-msvc -C Release --output-on-failure -j 2

.\.venv\Scripts\python.exe -m unittest discover -s tests -p "test_*.py" -v
```

Cross-build, inspection et packaging :

```powershell
.\.venv\Scripts\python.exe tools\portmaster\build.py --version 0.1.0
.\.venv\Scripts\python.exe tools\portmaster\inspect_elf.py build-portmaster\epic-pinball --require-sdl --require-stripped --max-glibc 2.28
.\.venv\Scripts\python.exe tools\portmaster\inspect_elf.py build-portmaster\epic-data --require-stripped --max-glibc 2.28
.\.venv\Scripts\python.exe tools\portmaster\package.py --allow-wip --overwrite
.\.venv\Scripts\python.exe tools\portmaster\package.py --allow-wip --overwrite
```

Contrôles finaux :

```powershell
git status --short --branch
git status --short --untracked-files=all -- data
```

Si `build-nosdl-msvc` est absent, le configurer avec `-DEPIC_BUILD_SDL=OFF` avant de le builder. Les intégrations réelles doivent skipper avec 77 si les données légales sont absentes. Comparer au moins deux ZIP consécutifs et vérifier sidecar/README/`VALIDATION.md`.

## 11. Revue avant commit ou packaging

1. Relire ce handoff, `README.md` et `docs/VALIDATION.md` ; vérifier branche et travail étranger avant toute modification.
2. Écrire le test qui échoue avant le handler, puis limiter le scope aux effets réellement prouvés.
3. Ne jamais exécuter l’original et ne jamais ajouter de données commerciales/extraites ou d’oracles dérivés au dépôt.
4. Exécuter build, toutes les suites disponibles, tests réels avec copie légale, build sans SDL et tests Python. Documenter tout skip.
5. Faire une revue ciblée des effets secondaires, ordres, timers, resets, refus et compatibilité des hashes.
6. Mettre à jour README, `docs/VALIDATION.md` et ce handoff ; marquer l’ancien paquet historique.
7. Cross-builder, inspecter les deux ELF, produire au moins deux ZIP identiques et vérifier allowlist, licences, exclusions, sidecar et hashes croisés.
8. Revérifier `git status` et que `data/` n’expose que son placeholder.
9. Ne committer que sur demande explicite, avec un Conventional Commit limité aux fichiers de la tranche. Ne jamais push sans autorisation explicite ; annoncer toute conséquence de release et respecter les hooks.
