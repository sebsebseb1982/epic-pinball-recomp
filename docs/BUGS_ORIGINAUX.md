# Bugs du jeu original

Ce fichier recense les anomalies relevées dans les programmes de 1993 pendant le portage.
**Le port les reproduit toutes** : en cas de doute, il fait ce que fait l'original. La liste
servira de base si une option de correction est ajoutée un jour ; cette option n'existe pas.

Aucun de ces bugs n'a été observé dans le jeu en marche : tous viennent de la lecture du code
machine. La colonne « Certitude » dit ce que cette lecture permet d'affirmer :

- **Avéré** : le code contredit son propre calcul, son propre texte, ou contient une branche
  qui ne peut jamais servir. L'erreur ne fait pas de doute.
- **Probable** : l'effet est certain, mais il pourrait être voulu.
- **À confirmer** : lecture à reprendre, ou table pas encore portée.

Pour chaque nouveau bug : un identifiant qui ne change plus, l'adresse dans le programme
original, l'effet pour le joueur, l'endroit du port qui le reproduit et la correction possible.
Les bugs du port lui-même n'ont pas leur place ici : ils se corrigent.

## Score et bonus

| Id | Table | Effet pour le joueur | Adresse | Dans le port | Certitude | Correction possible |
| --- | --- | --- | --- | --- | --- | --- |
| EP2-1 | EP2 | Le jackpot ne grossit presque pas : la partie haute du gain est ajoutée à la partie basse. | cs:2185 et huit autres | `Ep2Rules::grow_jackpot` | Avéré | Addition sur 32 bits |
| EP3-1 | EP3 | Le bonus simple est tronqué à 16 bits : au-delà de 65 535 points, il en perd une partie. | cs:25F9 | `Ep3Rules::plain_bonus` | Avéré | Garder le produit entier |
| EP4-1 | EP4 | À la huitième voiture, les deux moitiés du gain vont dans la partie basse du score : des points sont perdus, et le panneau affiche un nombre faux jusqu'au rafraîchissement suivant. | cs:2332 | `ep4_rules.cpp`, prix des voitures | Avéré | Addition sur 32 bits |
| EP5-1 | EP5 | Bumpers, couloirs extérieurs et centaines allumées : la retenue est oubliée, le score perd parfois 65 536 points. | cs:1571, 1C8E, 1CE5, 1D19 | `Ep5Rules::add_low` | Avéré | Propager la retenue |
| EP5-2 | EP5 | Un bonus de fin de bille est calculé, puis jamais versé. | cs:1F4A | `Ep5Rules::ball_end` | Avéré | Verser le bonus (change les scores) |
| EP6-1 | EP6 | Les millions de FROG et ANT oublient la retenue : 65 536 points perdus selon le score. | cs:2A73 | `Ep6Rules::spell` | Avéré | Propager la retenue |
| EP6-2 | EP6 | Après le prix des trois pommes, le code continue dans le dernier prix et ajoute 10 000 000. | cs:2314 | `ep6_rules.cpp`, prix 4 | Probable | S'arrêter après les pommes |
| EP7-1 | EP7 | Three ramps : les 3 000 000 vont dans la partie basse du score, presque tout est perdu. | cs:2A15 | `Ep7Rules::ramp_award` | Avéré | Addition sur 32 bits |
| EP7-2 | EP7 | Les 2 000 000 du navire oublient la retenue. | cs:23C8 | `ep7_rules.cpp`, navire | Avéré | Propager la retenue |
| EP8-1 | EP8 | Le message annonce « A HAND FOR 12M », mais 20 000 000 points sont donnés. | — | `ep8_rules.cpp`, main de gauche | Avéré (texte ou montant faux) | Choisir : 12 000 000, ou corriger le texte |
| EP10-1 | EP10 | EARTHQUAKE annonce 20 millions, mais donne 19 934 464 points. | cs:27D9 | `Ep10Rules::left_ramp` | Avéré | 20 000 000 |
| EP10-2 | EP10 | VOLCANO ERUPTION annonce 12 millions, mais donne 2 000 000 en plus des 2 000 000 habituels, soit 4 000 000. | cs:2B61 | `Ep10Rules::volcano` | Avéré (texte ou montant faux) | Choisir : 12 000 000, ou corriger le texte |
| EP10-5 | EP10 | La somme MULTI-PLAY n'est jamais remise à zéro : chaque nouveau multiball repaie les précédents dans son bonus. | ds:35E6 | `Ep10Rules::own_bonus_line` | Probable | La vider une fois payée |
| EP11-4 | EP11 | Au dernier palier, le bonus est payé dix fois mais le panneau écrit X9. | cs:3049, 4289 | `Ep11Rules::bonus_factor_shown` | Avéré | Écrire X10 |
| EP11-5 | EP11 | Le bonus a une ligne RAMPS, mais rien ne compte ces rampes : elle n'apparaît jamais. | ds:05F2 | `ep11_rules.cpp`, `bonus_lines` | Avéré | Compter les rampes (change les scores) |
| EP12-1 | EP12 | Les points des coffres à jouets s'affichent, mais ne sont jamais ajoutés au score. | cs:1F96 à 2088 | `Ep12Rules::chest` | Avéré | Ajouter les points (change les scores) |
| EP12-2 | EP12, EP13 | JUNK HEAP donne 4 999 990 points par palier au lieu de 5 000 000. | EP12 cs:2360, EP13 cs:2214 | `BumperValueRules::heap` | Avéré | 5 000 000 |
| EP13-1 | EP13 | BLIZZARD-12M donne 11 934 464 points, et MYSTERY-20M en donne 15 000 000. | ds:059C | `Ep13Rules::zebra_ramp` | Avéré (textes ou montants faux) | Choisir : corriger les montants ou les textes |

## Règles et déroulement

| Id | Table | Effet pour le joueur | Adresse | Dans le port | Certitude | Correction possible |
| --- | --- | --- | --- | --- | --- | --- |
| EP1-1 | EP1 | SHOOT AGAIN existe à la fin de bille, mais rien dans le programme ne l'active. | cs:3413, ds:5885 | `ep1_rules.cpp`, fin de bille | Avéré (sans effet visible) | Aucune : intention inconnue |
| EP1-2 | EP1 | À plusieurs, l'aiguillage de la table reste comme le joueur précédent l'a laissé. | — | `ep1_rules.cpp`, changement de joueur | Probable | Le remettre au changement de joueur |
| EP1-3 | EP1 | À plusieurs, un écran de bonus qui revient pendant l'attente prend le multiplicateur du joueur suivant. | — | `ep1_rules.cpp`, fin de bille | Probable | Mémoriser le multiplicateur |
| EP3-2 | EP3 à EP13 | En démo, le lanceur reste tiré pour toujours et la bille ne part jamais. | EP3 cs:0916 | `demo_holds_plunger` | Avéré | Relâcher en fin de course, comme EP1 |
| EP5-3 | EP5 | L'extra ball ne peut jamais s'allumer. | cs:1F4A | `Ep5Rules::ball_end` | Avéré | Aucune : condition d'origine inconnue |
| EP5-4 | EP5 | Un couloir allumé ne sert à rien : les bumpers comparent la couleur à 8 et 9, qui n'arrivent jamais. | cs:1546, 1552 | `Ep5Rules::kicker` | Avéré | À étudier : quelles couleurs étaient visées |
| EP7-3 | EP7 | Une bille de plus arrive pendant le mode du plongeur, et la première s'arrête où elle est, comme dans la poche d'air. | cs:2AE2 | `Ep7Rules::ramp_award` | Avéré | Ne pas immobiliser la bille |
| EP8-2 | EP8 | Après TRY AGAIN, la bille rejouée reste en TILT. | cs:3276 | `Ep8Rules`, fin de bille | Probable | Effacer le TILT |
| EP9-2 | EP9 | Les lampes 2X à 16X restent allumées quand le multiplicateur revient à 1. | cs:0DF2 | `Ep9Rules::bonus_over` | Avéré | Les éteindre avec lui |
| EP10-4 | EP10 | Les trous à œufs paient même après un TILT, contrairement aux autres trous. | cs:24DC | `Ep10Rules::egg_hole` | Probable | Tester le TILT |
| EP11-8 | EP9 à EP13 | Le multiplicateur de bonus ne revient à 1 que si la bille suivante part avant la fin du décompte. Le joueur qui attend le garde pour la bille suivante. | EP9 cs:0DF2 et 405F, EP10 cs:0C49, EP11 cs:0C88, EP12 cs:0B7B, EP13 cs:0B30 | `PanelRules::plunger_released` | Avéré | Le remettre à 1 dans les deux cas |
| EP11-9 | EP9 à EP13 | À plusieurs, TOTAL BONUS affiche le multiplicateur du joueur suivant. Les points versés sont justes. | EP9 cs:3FD2 | `PanelRules::bonus_step` | Avéré | Mémoriser le multiplicateur |
| EP11-1 | EP11 à EP13 | Quand le troisième bumper finit de clignoter, le code efface l'état du deuxième. | EP11 cs:116A, EP12 cs:103A, EP13 cs:0FDB | `PanelRules::before_scan` | Avéré | Effacer le bon état |
| EP11-3 | EP11 | VENUS allume l'extra ball des deux couloirs extérieurs, mais celui de gauche ne la donne jamais : il teste un autre bit. | cs:2574, 2ABD | `Ep11Rules::reach_planet`, `outlane` | Avéré | Tester le bon bit à gauche |

## Affichage et son

| Id | Table | Effet pour le joueur | Adresse | Dans le port | Certitude | Correction possible |
| --- | --- | --- | --- | --- | --- | --- |
| EP3-3 | EP3 | La palette complète n'est jamais rechargée après l'introduction : les couleurs restent un peu en dessous. | — | `ep3_rules.cpp`, disposition | Probable | Charger la palette au premier lancer |
| EP5-5 | EP5 | Le son des slingshots est toujours remplacé par celui des bumpers. | cs:1424 | `Ep5Rules::kicker` | Avéré | Jouer le son 2 |
| EP6-3 | EP6 | Un message est trop long : il ne s'affiche jamais. | ds:0242 | `ep6_rules.cpp`, lames | Avéré | L'afficher sur deux lignes |
| EP7-4 | EP7 | Le bonus des récifs n'affiche qu'un chiffre : les unités écrasent les dizaines. | cs:4350 | `BonusLine::one_digit` | Avéré | Écrire les deux chiffres |
| EP8-3 | EP8 | Les messages trop larges pour le panneau ne s'affichent pas. | — | `TableRules::message` | Avéré | Police plus petite |
| EP9-1 | EP9 | La cible de droite de la paire du bas allume aussi la lampe SUPER IMPLANT de gauche, qui ne s'éteint pas avec elle. | cs:24A7 | `Ep9Rules::lower_pair` | Avéré | N'allumer que la lampe de droite |
| EP10-3 | EP10 | Quand le bonus montre MULTI-PLAY, la ligne TOTAL BONUS n'apparaît pas, ou NO BONUS prend sa place. Les points versés sont justes. | cs:41F1 à 4240 | `Ep10Rules::own_bonus_line` | Avéré | Garder la ligne dans le compte |
| EP11-2 | EP10 à EP13 | SHOOT AGAIN prend sa police et son effet dans un reste de calcul, parfois la partie basse du score. | EP10 cs:3086, EP11 cs:307C, EP12 cs:30AA, EP13 cs:2D7D | `PanelRules::ball_end` | Avéré | Charger une police et un effet fixes |
| EP11-6 | EP11 | HYPERSPACE change la couleur du texte et ne la remet pas : les textes suivants peuvent la garder. | cs:26CB et suivantes | `Ep11Rules::hyperspace` | Probable | Remettre la couleur |
| EP11-7 | EP11 | Un effet de texte devait faire un bruit, mais sa minuterie commence après l'instant prévu : il est muet. | cs:3DE8 | `PanelDmd::move`, effet 11 | Avéré | Jouer le bruit au départ de l'effet |
| EP12-3 | EP12, EP13 | Rien ne fixe la place du texte JUNK HEAP : il tombe en général sous le panneau, et on ne le voit pas. | EP12 cs:238A | `BumperValueRules::heap` | Avéré | Lui donner une place |
| EP12-4 | EP12 | PAINT SHOP change la couleur du texte et ne la remet pas : les textes suivants peuvent la garder. | cs:2820 et suivantes | `Ep12Rules`, atelier de peinture | Probable | Remettre la couleur |

## Menu et pages d'aide

Ces entrées concernent `PINBALL.EXE` et `ORDER.EXE`, pas les tables.

| Id | Programme | Effet pour le joueur | Adresse | Dans le port | Certitude | Correction possible |
| --- | --- | --- | --- | --- | --- | --- |
| MENU-1 | PINBALL.EXE | La page d'une table n'écrit que le premier mot de son nom : POT au lieu de POT OF GOLD, CRASH au lieu de CRASH AND BURN. | cs:1F56 | `MainMenu::write_table_page` | Probable | Écrire le nom sur deux lignes |
| MENU-2 | PINBALL.EXE | Dans les options d'une table, Échap oublie les changements, sauf si le curseur est sur EXIT. | cs:4880 | `MainMenu::table_options` | Probable | Garder les changements dans les deux cas |
| MENU-3 | PINBALL.EXE | Valider un meilleur score sans taper de lettre laisse « ??? » : la page redemande aussitôt les initiales, sans moyen de refuser. | cs:2104 | `MainMenu::type_initial` | Probable | Mettre trois espaces |
| MENU-4 | PINBALL.EXE | Le programme ramène le nombre de billes entre 3 et 6, puis n'utilise pas ce calcul. | cs:3DB6 | `MainMenu::play`, non reproduit car sans effet | Avéré | Aucune : sans effet |
| MENU-5 | ORDER.EXE | Entrée et Espace vont à la page qui suit dans le fichier, et non à la page suivante que la page annonce. | cs:0285 | `HelpViewer::press_in_text` | Avéré | Aller à la page annoncée, comme les flèches |
| MENU-6 | ORDER.EXE | La couleur 255 garde sa valeur précédente au changement de page : une boucle s'arrête une couleur trop tôt. | cs:03A5 | `HelpViewer::load_palette` | Avéré | Charger les 256 couleurs |
