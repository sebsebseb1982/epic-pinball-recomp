# Développement

**État courant : M0, M1, M2a, M2b, M2c, M2d, M2e, M2f (EP7 headless), M3a, M3b, M3c, M3d, M3e, M3f, M3g, M3h, M3i, M3j, M3k, S1a (scopes d’état), S1b (drain/serve opt-in borné), S2 (diverter/edits pixels atomiques), S3a/S3b (right hole/progression armée sans multiball), S4a0 (décodage DMD data-only sans capacités strictes), S4a (F5 borné entry/timer 35/eject), S4b0 (validateur sémantique test-only hors production), runners stricts AL=1/AL=3 test-only et infrastructure de métadonnées TextRef persistantes, M4a, M4b1 et
M4b2 validés ; M5a (launcher custom, options et high scores) implémenté,
testé avec des chemins synthétiques/dummy et packagé de façon reproductible.
S4c ajoute un noyau DMD strict de production (`src/game/ep1_dmd_kernel.*`, effets
1/3/8/9 depuis S4d, 11 depuis S5b) et les actions F5 timer 65. Il est actif par défaut, launcher
compris ; `--legacy-dmd` rétablit l’ancienne approximation statique. S4e ajoute la
file sonore, la fréquence live et les balayages d’EP1 (`src/game/ep1_sound.*`).
S5a ajoute les multiballs du right hole (levels 3/5/7), l’horloge des modes et le
jackpot FB. S5b ajoute les objectifs des rampes F9, les modes 3/4 et l’effet DMD 11.
S5c remplace la boucle simplifiée par la fin de bille originale à un joueur (bonus, bille
rejouée, bille suivante, fin de partie) et ajoute les effets DMD 0, 2, 6 et 100 ;
`--legacy-ball-cycle` rétablit l’ancienne boucle. S5d fait tourner par défaut les lampes des
couloirs FA avec les flippers, comme l’original ; les modes de compatibilité ne le font
qu’avec `--flipper-lane-rotation`. S6a ajoute les parties de 1 à 4 joueurs (`--players N` ou ligne EP1
du launcher), les écrans SCORES et GAME OVER et l’effet DMD 5. S6b ajoute la pause (P) et l’écran
QUIT? [Y/N] (Échap ou Q), qui arrêtent l’image en son milieu puis la terminent. S7a ajoute
l’introduction, la démo, les textes d’aide, les touches T/M/S/Entrée, le nombre de billes, la
gravité et la fenêtre originale de 320x240, dont la vue est calculée par les règles.
S8 à S14 ajoutent les règles d’EP2 à EP8 sur un moteur commun, `src/game/table_rules.*`.
S15 ajoute EP11 et la couche commune aux tables à panneau, `src/game/panel_dmd.*` et
`src/game/panel_rules.*`. S16 ajoute EP12 et EP13, dont les règles communes sont dans
`src/game/bumper_value_rules.*`. S17 ajoute EP9 et EP10 : les treize tables ont leurs règles.
S18 ajoute le menu de PINBALL.EXE et la visionneuse d’aide d’ORDER.EXE. S19 corrige les rampes
d’EP9 à EP12 et l’image du flipper droit d’EP9 et EP13.**

Pour ajouter une table : écrire `epN_rules.*` (un `TableLayout` d’adresses et une classe
dérivée de `TableRules`, ou `PanelLayout` et `PanelRules` pour EP9 à EP13), l’ajouter à `CMakeLists.txt` (sources et parties de test), à la
fabrique et à la disponibilité dans `table_rules.cpp`, à `supports_table_rules`, puis une
partie de référence dans `tests/table_games_main.cpp`.
Trois tests de liens Windows sont explicitement skippés faute de privilège.
Les résultats chiffrés et leurs limites sont dans `docs/VALIDATION.md`.

## Architecture cible

Les dépendances vont dans un seul sens :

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

## S18 — menu original

- `src/core` lit les fichiers : `intro_file.*` (INTRO.PIN), `menu_program.*` (textes et tables
  de PINBALL.EXE), `menu_state.*` (HISCORE.PIN et CONFIG.PIN), `help_file.*` (.TFP) et
  `text_screen.*` (END.PIN).
- `src/ui` contient le menu (`main_menu.*`), ses textes faits de points (`dot_text.*`), ses
  fondus (`menu_screen.*`) et la visionneuse d’aide (`help_viewer.*`). Le menu est écrit comme
  l’original, en séquence : il attend chaque retour d’écran par l’interface `MenuHost`.
- `src/platform/menu_app.*` est l’hôte SDL (70,086 images par seconde, son, sauvegarde) et
  `menu_keys.*` traduit clavier et manette en codes de clavier PC.
- Une table lancée par le menu utilise la même fenêtre (`run_play_windowed`) et rend ses scores.
  `GameOptions::returns_to_menu` lui fait terminer son fondu, puis quitter.
- Sans mode, `epic-pinball` lance ce menu, y compris dans le script PortMaster.

## S21 — mises à jour, journal et version

- `src/update` ne connaît ni SDL ni l’interface : requêtes HTTPS (WinHTTP, ou libcurl chargée à
  l’exécution), lecture de la réponse de GitHub, archives ZIP et TAR.GZ, installation
  transactionnelle (`.update/`, `.old`), relance. `src/platform/updates.*` pose les questions ;
  `menu_app.cpp` les montre au-dessus du menu principal seulement.
- Rien ne part sur le réseau avant l’accord du joueur, gardé dans `updates.cfg` du dossier
  `--saves`. Les tests n’utilisent jamais le réseau (`tests/make_update_fixtures.py` écrit leurs
  archives).
- La sortie d’erreur (`log.txt` sur console) donne l’écran, la manette, le son et la durée des
  images (`frame_times.h`).
- Le code doit compiler avec **GCC 11 et SDL 2.0.20** (Ubuntu 22.04) : pas de constante SDL plus
  récente.

## M5a — launcher custom et persistance

- `src/platform/launcher.*` contient le modèle de menu, les modes réellement
  disponibles, la fonte 5×7 propre au projet et la saisie des initiales. Ce menu
  ne reproduit pas `PINBALL.EXE`.
- `src/core/persistence.*` conserve `settings.json` et `highscores.json` dans
  `%APPDATA%/epic-pinball`, `~/.local/share/epic-pinball` (ou
  `$XDG_DATA_HOME/epic-pinball`) ou le répertoire `--saves`. PortMaster utilise
  `ports/epic-pinball/conf`.
- Les chemins sont résolus en absolu à la construction. Les liens symboliques
  finaux stables sont refusés et les temporaires sont créés exclusivement
  (`CREATE_NEW` / `O_EXCL`). Les erreurs I/O ne sont pas confondues avec un JSON
  invalide.
- Lecture, diagnostic, quarantine et écriture sont sérialisés par des verrous
  `settings.json.lock` et `highscores.json.lock` entre processus coopérants.
  Remplacer hostilement la topologie des répertoires pendant un appel est hors
  de ce modèle ; ce n’est pas un sandbox contre un attaquant local.
- Sous Linux, la quarantine `.bad` exige `renameat2(RENAME_NOREPLACE)` et échoue
  sans toucher au fichier si cette primitive est indisponible. Le fallback
  `link()+unlink()` est volontairement interdit. Sous Windows, `MoveFileExW`
  sans `REPLACE_EXISTING` protège la destination.
- L’ajout d’un high score recharge une copie locale sous verrou avant l’insertion
  et l’écriture atomique ; l’état mémoire ne change qu’après succès. Le top 10 et
  l’ordre stable des égalités restent dans `HighScoreBook`.
- `data/HISCORE.PIN` n’est ni lu ni parsé. Son import documenté reste à faire.
- `src/platform/sdl_display.*` possède la fenêtre SDL. Le prompt 640×480
  redimensionne la fenêtre EP1 réelle puis restaure sa géométrie, au lieu de
  seulement changer la taille logique du renderer.

`tools/native` contient les vérificateurs headless. `tools/analysis` et
`tools/epic_pinball` contiennent l’analyse statique ; leurs résultats ne sont
jamais des sources du build. `tools/portmaster` contient le cross-build,
l’inspection ELF et le package à allowlist exacte.

## Options CMake prévues

- `EPIC_BUILD_TESTS` : tests natifs et CTest ;
- `EPIC_BUILD_SDL` : application graphique, sinon core/outils seuls ;
- `EPIC_FETCH_SDL` : téléchargement de SDL2 épinglé si le système ne le fournit pas ;
- `EPIC_SANITIZE` : AddressSanitizer (et UBSan hors MSVC) sur le code du projet, pas sur
  libopenmpt. Avec MSVC x64, il faut le composant « AddressSanitizer » de Visual Studio ; à défaut,
  `-A Win32` peut suffire ;
- `EPIC_VERSION` : version affichée par `--version`, `dev` par défaut. Seul un vrai numéro de
  version fait chercher des mises à jour ;
- `EPIC_SDL2_STUB_LIB` et `EPIC_SDL2_HEADERS` : link stub AArch64 PortMaster.

Le code classique utilise des entiers et une sémantique 16-bit explicite.
Les options non-MSVC propagent `-ffp-contract=off` aux modules concernés afin
d’éviter des trajectoires différentes par contraction FMA sur ARM.

## Ordre d’implémentation

1. **M0 — entrées et formats.** Hashes, MZ, playfield, PCX, palettes, sprites,
   SFX/PSM et `epic-data --check-data`.
2. **M1 — visionneuse.** Sélection des 13 tables, previews, playfield,
   palette, flippers et ball ; captures headless. Ce n’est toujours pas le jeu.
3. **M2 — simulation.** Intégration, collisions, flippers, plunger, nudge/tilt,
   drain et traces déterministes, d’abord EP1 puis toutes les tables.
4. **M2f — EP7 headless flat-wall.** Métadonnées et provenances décodées,
   opt-in `flat_wall_only` refusé par défaut, une bille layer 0, sondes
   `empty`/`wall` seulement, arrêt drain explicite. Serve, plunger, autres
   contacts, sensors, règles et effets DS 50EE/50F0/50F6 restent hors scope.
5. **M3 — règles.** Sensors, scores, lamps, messages, rampes, multiball,
   timers et fins de bille, réécrits sémantiquement en C++. Couvrir les
   opérations non supportées au lieu de les ignorer silencieusement. Les graphes
   statiques et traces documentés servent d'oracles : aucun backend x86 direct
   n'est utilisé, et aucun interpréteur du code original n'est embarqué.
6. **M4 — audio.** SFX/PSM hors ligne et temps réel (preuves dans
   `docs/AUDIO.md`), clavier/manette de jeu et captures scriptées.
7. **M5a — application persistante.** Launcher custom, options, high scores et
   saves hors de `data/` ; ce n’est pas le menu original.
8. **M5 — distribution.** Packages desktop/AArch64, validations réelles,
   puis seulement enhancements. Le self-update transactionnel est écrit (S21).

## Commandes

Configuration Windows :

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Configuration Linux :

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Tests Python :

```sh
python -m pip install -r tools/requirements-analysis.txt
python -m unittest discover -s tests -p "test_*.py" -v
```

Vérification des vraies données, lorsqu’elles sont présentes :

```sh
build/Release/epic-data.exe --check-data data   # Windows
build/epic-data --check-data data               # Linux
```

## Règles de revue

- Toute limite de lecture est testée avec un flux tronqué ou hostile.
- Les tests avec assets sont optionnels et explicitement skippés sinon.
- Une visionneuse n’est pas présentée comme un jeu ; une routine de physique
  n’est pas présentée comme les règles complètes d’une table.
- Les différences original/enhanced sont centralisées et documentées.
- Les résultats et trous de validation vont dans `docs/VALIDATION.md`.
