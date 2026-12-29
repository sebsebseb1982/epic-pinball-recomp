# Poser le socle des futurs portages

Le dénominateur commun le plus défendable n’est pas une liste de fonctionnalités, mais un **contrat de reconstruction et de preuves** : réimplémenter le moteur, figer les éditions et les droits, séparer le cœur de la plateforme, tester sans données commerciales puis avec des données légales optionnelles, et publier un statut daté. Dans l’échantillon de **cinq projets non-fork** issu d’un balayage de **56 dépôts publics**, C++20/SDL2, CMake/CTest, Windows/Linux, la licence GPL v3 ou ultérieure et Conventional Commits sont annoncés dans les cinq README ; cela décrit ce mainteneur à cette date, pas une loi universelle ([API publique](https://api.github.com/users/sebsebseb1982/repos?per_page=100&page=1) ; [matrice de l’échantillon](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L107-L119)). Certaines revues de code renforcent ce socle par des lecteurs bornés, des tests headless et des tranches verticales, mais ces pratiques ne sont pas également documentées partout. PortMaster, REA, l’interdiction absolue d’exécuter l’original, Android, le mode enhanced, le réseau, les traductions, l’auto-update, les captures réelles et les skills restent des options ou des exceptions. Les contradictions historiques montrent surtout qu’un README ne suffit pas : il faut croiser sources, hashes effectifs, configuration CI et essais réels. Ce rapport propose donc une base majoritaire, des choix explicites et une checklist directement réutilisable pour le prochain dépôt.

## Périmètre, date et limites de preuve

**Date du rapport : 28 décembre 2026.** La recherche part d’un balayage public de 56 dépôts, puis retient cinq reconstructions non-fork au sens des métadonnées de sélection : The Incredible Machine, 3D Ultra Minigolf, Jill of the Jungle, Crusader: No Remorse et Crusader: No Regret. `epic-pinball-recomp`, quatre forks et les projets sans indice explicite de reconstruction sont exclus du noyau chiffré ; No Regret reste néanmoins une dérivation moteur explicite de No Remorse ([protocole de sélection](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L7-L35)).

Le biais est donc double : **un seul mainteneur, des projets tous créés en 2026** ([dates et liste API](https://api.github.com/users/sebsebseb1982/repos?per_page=100&page=1)), et une généalogie de code et de documents qui se citent. Les notices montrent notamment une réutilisation des outils PortMaster et de l’update ; cinq dépôts ne représentent pas cinq validations indépendantes ([notices TIM](https://github.com/sebsebseb1982/the-incredible-machine-recomp/blob/4ace1ead00ee43408492cdcc2a86ddccdb0a1691/THIRD_PARTY_NOTICES.md#L7-L23) ; [notices Jill](https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/blob/58b24f3379b5e6e8d2d04aff8f89ff9ee6d5a9bb/THIRD_PARTY_NOTICES.md#L11-L26)). La sélection par nom/README peut aussi manquer un projet ambigu et exclut les dépôts privés, supprimés ou ceux d’autres mainteneurs.

Prises ensemble, les trois notes primaires ont des profondeurs différentes : revue de fichiers, workflows et histoire pour TIM, Minigolf, Jill et les deux Crusader, mais matrice générale fondée surtout sur les README et métadonnées. **Aucun build, test, workflow distant, jeu original, jeu reconstruit ou essai matériel n’a été exécuté indépendamment pour cette recherche.** Les nombres de tests, parties et essais cités sont donc des déclarations à dater ou des constats statiques, jamais des résultats reproduits ici ([note TIM/ensemble](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L9-L35) ; [note Minigolf/Jill](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L9-L13) ; [note Crusader](research_notes/Attentes%20communes%20des%20portages/crusader.md#L9-L20)).

Dans la suite, **[Observé]** désigne un fichier ou un historique examiné, **[Déclaré]** une affirmation du projet non reproduite, et **[Recommandation]** un choix proposé pour le futur port. « Majorité » signifie toujours **majorité de cet échantillon**, jamais une règle universelle de rétro-ingénierie.

### Ce que chaque projet apporte à l’échantillon

| Projet et instantané | Apport principal au référentiel — pas une validation indépendante | Références épinglées |
|---|---|---|
| **The Incredible Machine** — `4ace1ead00ee43408492cdcc2a86ddccdb0a1691` | Analyse statique REA/Ghidra, données DOS externes et hashes documentés, architecture CMake, tests conditionnels, PortMaster/update/skills ; statut alpha et limites explicites. | [commit](https://github.com/sebsebseb1982/the-incredible-machine-recomp/commit/4ace1ead00ee43408492cdcc2a86ddccdb0a1691) ; [README](https://github.com/sebsebseb1982/the-incredible-machine-recomp/blob/4ace1ead00ee43408492cdcc2a86ddccdb0a1691/README.md#L3-L72) |
| **3D Ultra Minigolf** — `c639e0eadbe362241afe928732225e1c8369758f` | Méthode en tranches verticales, lecteurs bornés, simulation headless, ajouts documentés ; contraste entre hashes hors ligne et identification runtime par noms/tailles. | [commit](https://github.com/sebsebseb1982/3d-ultra-minigolf-recomp/commit/c639e0eadbe362241afe928732225e1c8369758f) ; [RECONSTRUCTION](https://github.com/sebsebseb1982/3d-ultra-minigolf-recomp/blob/c639e0eadbe362241afe928732225e1c8369758f/docs/RECONSTRUCTION.md#L1-L74) ; [data_locator.cpp](https://github.com/sebsebseb1982/3d-ultra-minigolf-recomp/blob/c639e0eadbe362241afe928732225e1c8369758f/src/core/data_locator.cpp#L110-L171) |
| **Jill of the Jungle** — `58b24f3379b5e6e8d2d04aff8f89ff9ee6d5a9bb` | SHA-256 effectif pour les EXE reconnus, `HeadlessHost`, demos et sessions scriptées, allowlist PortMaster exacte ; outils et update hérités de Minigolf, statut console expérimental. | [commit](https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/commit/58b24f3379b5e6e8d2d04aff8f89ff9ee6d5a9bb) ; [data.cpp](https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/blob/58b24f3379b5e6e8d2d04aff8f89ff9ee6d5a9bb/src/core/data.cpp#L101-L153) ; [package.py](https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/blob/58b24f3379b5e6e8d2d04aff8f89ff9ee6d5a9bb/tools/portmaster/package.py#L151-L206) |
| **Crusader: No Remorse** — `fa0c90039021fe0b23c4b9e9d91ee37d8e6f2c1a` | Réécriture manuelle tracée par `@orig`, lecteurs de formats, tests publics/e2e conditionnels, comparaisons différentielles partielles et option Android. | [commit](https://github.com/sebsebseb1982/crusader-no-remorse-decomp/commit/fa0c90039021fe0b23c4b9e9d91ee37d8e6f2c1a) ; [conventions](https://github.com/sebsebseb1982/crusader-no-remorse-decomp/blob/fa0c90039021fe0b23c4b9e9d91ee37d8e6f2c1a/enhancements.md#L3-L12) ; [CMake](https://github.com/sebsebseb1982/crusader-no-remorse-decomp/blob/fa0c90039021fe0b23c4b9e9d91ee37d8e6f2c1a/CMakeLists.txt#L1-L90) |
| **Crusader: No Regret** — `eeaf67d2e9adcc9ff46d1da5bd292c0e57919d70` | Réévaluation routine par routine d’un moteur hérité, reciblage `@orig`, tests sur données réelles conditionnelles ; contradiction entre statut README et rapport généré, pas d’Android dans l’arbre examiné. | [commit](https://github.com/sebsebseb1982/crusader-no-regret-decomp/commit/eeaf67d2e9adcc9ff46d1da5bd292c0e57919d70) ; [README](https://github.com/sebsebseb1982/crusader-no-regret-decomp/blob/eeaf67d2e9adcc9ff46d1da5bd292c0e57919d70/README.md#L16-L65) ; [REGRET_DIFF](https://github.com/sebsebseb1982/crusader-no-regret-decomp/blob/eeaf67d2e9adcc9ff46d1da5bd292c0e57919d70/docs/REGRET_DIFF.md#L1-L20) |

## Le socle majoritaire devient un contrat de preuves

### Les convergences chiffrées restent limitées au noyau de cinq

| Critère | Constat [Déclaré] dans les README, non reproduit ici | Portée pour le futur |
|---|---|---|
| C++20 et SDL2 | **5/5** l’annoncent. | Socle candidat, à confirmer dans le CMake réel. |
| CMake et CTest | **5/5** documentent les commandes. | Build reproductible et tests enregistrés, pas seulement un exécutable. |
| Copie originale et non-redistribution | **5/5** déclarent une copie fournie par l’utilisateur et une politique de non-redistribution des fichiers de jeu. | Politique BYOG à traduire en exclusions Git et package effectives, avec exceptions documentées. |
| Windows et Linux | **5/5** les annoncent. | Deux cibles initiales raisonnables, avec des preuves séparées. |
| GPL v3 ou ultérieure | **5/5** l’annoncent pour le code/la documentation. | Choix majoritaire, pas une autorisation sur les assets tiers. |
| Conventional Commits | **5/5** documentent un versionnage qui en dérive. | Automatisation utile, mais règles `major`/`minor` à aligner. |

Ces comptes viennent de la matrice de l’échantillon, pas d’un audit homogène de chaque ligne de code ([source de la matrice](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L107-L119)). Ils ne disent ni que les builds réussissent aujourd’hui, ni que les jeux sont fidèlement terminés.

### Méthode de reconstruction et fidélité

**[Observé]** Les projets réimplémentent un moteur au lieu de se contenter d’empaqueter l’original. Minigolf documente une progression par petit périmètre, pseudocode et assembleur/xrefs, C++ maintenable, tests puis appelant réel ; les Crusader utilisent des annotations `@orig` pour relier les routines à un exécutable précis, et TIM conserve des adresses et des tables de provenance ([Minigolf](https://github.com/sebsebseb1982/3d-ultra-minigolf-recomp/blob/c639e0eadbe362241afe928732225e1c8369758f/docs/RECONSTRUCTION.md#L47-L74) ; [No Remorse](https://github.com/sebsebseb1982/crusader-no-remorse-decomp/blob/fa0c90039021fe0b23c4b9e9d91ee37d8e6f2c1a/enhancements.md#L3-L12) ; [TIM](https://github.com/sebsebseb1982/the-incredible-machine-recomp/blob/4ace1ead00ee43408492cdcc2a86ddccdb0a1691/README.md#L118-L138)).

**[Recommandation]** Écrire pour chaque module un contrat `édition → offsets/xrefs → preuve → routine réécrite → ajout éventuel → écart connu → oracle de validation`. La fidélité est un objectif mesuré par zones, jamais une équivalence totale déduite d’un README, d’un `0 TODO` ou d’une CI verte. Les différences de rendu, d’entrée, de sauvegarde, d’audio et de règles doivent rester visibles.

### Analyse statique, lecteurs bornés et droits sur les données

**[Observé]** Ghidra, les lecteurs statiques et l’examen des exécutables comme données sont au centre des revues ; les pseudocodes et sorties d’analyse sont généralement exclus de Git. Les cinq projets déclarent une copie originale externe, tandis que TIM assume des constantes générées et des captures, et que les Crusader distinguent les `port.txt` des données traduites non distribuées ([TIM, exclusion et exceptions](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L51-L55) ; [Crusader, politique des données](research_notes/Attentes%20communes%20des%20portages/crusader.md#L33-L38)).

**[Recommandation]** Exiger une copie obtenue légalement, des répertoires `data/`, saves et configuration séparés, et des règles `.gitignore` **et** package qui couvrent aussi les dépendances croisées. Les lecteurs doivent borner tailles, offsets, allocations et nombres d’éléments, puis rejeter les entrées tronquées, malformées ou hostiles sans lecture hors limites. Conserver les outils et versions d’analyse épinglés, les preuves locales et la provenance des fichiers générés ; ne pas qualifier le projet de *clean-room* sans analyse technique et juridique propre.

### Architecture C++20/SDL2/CMake et identification des versions

**[Observé]** Le socle annoncé est bien C++20/SDL2/CMake/CTest ; les revues approfondies décrivent CMake 3.21+, des bibliothèques cœur/moteur/jeu/plateforme et des outils de données séparés. L’isolation SDL n’est cependant pas absolue : le `src/main.cpp` de Minigolf inclut directement SDL malgré la formule documentaire « SDL dans platform » ([CMake TIM](https://github.com/sebsebseb1982/the-incredible-machine-recomp/blob/4ace1ead00ee43408492cdcc2a86ddccdb0a1691/CMakeLists.txt#L1-L72) ; [exception Minigolf](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L83-L84)).

**[Recommandation]** Choisir un graphe de dépendances à sens unique, garder le cœur de simulation sans SDL, abstraire horloge, entrées, image, audio, stockage et update derrière une interface hôte, et vérifier les includes réels. Geler les éditions, fichiers requis/optionnels et empreintes SHA-256 avant le code. Distinguer **identification par nom/taille**, **vérification d’un digest**, et **capacité réelle à décoder/jouer** : si le runtime prétend vérifier un SHA-256, le calcul et la comparaison doivent réellement exister pour le périmètre annoncé.

### Tests synthétiques, données réelles et tranches headless

**[Observé]** Les revues retrouvent des tests publics sans données commerciales, des tests e2e ou natifs conditionnés par un chemin vers des données légales, et des simulations/menus headless. Jill utilise un hôte sans écran, son ni temps réel ; TIM conditionne plusieurs suites à `TIM_GAME_DATA` ; les Crusader séparent `tests/` et `e2e/` ([Jill CMake](https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/blob/58b24f3379b5e6e8d2d04aff8f89ff9ee6d5a9bb/CMakeLists.txt#L168-L205) ; [TIM CMake](https://github.com/sebsebseb1982/the-incredible-machine-recomp/blob/4ace1ead00ee43408492cdcc2a86ddccdb0a1691/CMakeLists.txt#L178-L270) ; [Crusader CMake](https://github.com/sebsebseb1982/crusader-no-remorse-decomp/blob/fa0c90039021fe0b23c4b9e9d91ee37d8e6f2c1a/CMakeLists.txt#L327-L450)). La méthode explicite en tranches verticales est documentée chez Minigolf, pas démontrée comme historique commun à tous.

**[Recommandation]** Faire exécuter en CI tout ce qui est synthétique, et ignorer explicitement les tests réels absents avec un code de skip documenté. Pour chaque tranche, enchaîner preuves, format, décodeur borné, fixtures synthétiques, vérificateur headless, appelant C++ réel, comparaison et limites écrites. Enregistrer les commandes, le commit, la date, la plateforme, les réussites et les skips réellement obtenus ; ne jamais recopier un ancien compte de tests.

### Builds, documentation, licences et gouvernance honnête

**[Observé]** Windows/Linux sont les cibles communes annoncées, avec des workflows desktop dans les revues approfondies. Les projets documentent aussi contribution, releases et écarts, mais `THIRD_PARTY_NOTICES` est absent des deux Crusader et plusieurs assets y sont sans licence indiquée ; la GPL du code ne règle pas ces droits ([note Crusader, licences et assets](research_notes/Attentes%20communes%20des%20portages/crusader.md#L45-L49)). Conventional Commits est commun, tandis que la configuration semantic-release et les documents divergent sur les breaking changes.

**[Recommandation]** Construire et tester Windows/Linux sur de vrais runners, produire des archives et sommes de contrôle, et tenir une matrice `édition × cible × niveau de validation`. Fournir README, CONTRIBUTING, RELEASING, LICENSE et THIRD_PARTY_NOTICES, puis les documents reconstruction/formats/validation/traduction utiles au jeu. Choisir une politique de branches et de versions, aligner configuration, hooks et documentation, et publier un statut par plateforme distinguant compilé, testé, lancé, partie scriptée, partie humaine et essai matériel.

### Une matrice de statut remplace les adjectifs ambiguës

| Niveau affiché | Preuve minimale à conserver | Inférence interdite |
|---|---|---|
| **Compilé** | Commande, commit, toolchain, OS et artefact produit. | Le programme démarre ou le jeu est jouable. |
| **Tests synthétiques** | Suites exécutées, résultat, date et fixtures couvertes. | Les données commerciales ou toutes les éditions sont validées. |
| **Tests sur données réelles** | Édition et hashes utilisés, commande, réussites et skips. | Toutes les versions ou tous les scénarios sont couverts. |
| **Lancé / partie scriptée** | Scénario, bornes, trace ou log et comportement observé. | Une personne a terminé le jeu ou le matériel est validé. |
| **Partie humaine** | Version, plateforme, date, parcours et problèmes rencontrés. | Les autres OS, manettes ou firmwares sont validés. |
| **Essai matériel** | Modèle, firmware, commit, durée, scénario complet ou limité et logs. | Les autres consoles, le catalogue PortMaster ou la fidélité totale sont acquis. |

Cette matrice est une **[Recommandation]** déduite des écarts de statut documentés, pas un format déjà présent à l’identique dans les cinq projets. Elle permet de conserver les mots « alpha », « playable » ou « expérimental » seulement avec leur périmètre et leurs preuves.

## Les options et exceptions se décident au cas par cas

| Option ou exception | Ce que montre la majorité ou les minorités de l’échantillon | Règle proposée pour le prochain port |
|---|---|---|
| **PortMaster** | Mentionné dans **5/5** README, mais avec des statuts différents : paquet documenté, expérimental, ou contradiction entre packaging et publication annoncée. Un cross-build et une inspection ELF ne prouvent ni lancement ni catalogue officiel ([matrice PortMaster](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L118-L120) ; [contradiction No Remorse](research_notes/Attentes%20communes%20des%20portages/crusader.md#L84-L84)). | Option fréquente, pas acquise. Si retenue : cible AArch64/glibc/SDL épinglée, lanceur, allowlist exacte recommandée, ZIP reproductible, licences, inspection ELF et essai matériel daté avant « supporté ». |
| **REA spécifiquement** | REA/Ghidra apparaît dans TIM et Minigolf ; Jill documente un export Ghidra direct, et les Crusader une décompilation manuelle avec Ghidra. REA n’est donc pas un standard 5/5 ([note Minigolf/Jill](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L21-L21) ; [note TIM](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L51-L52) ; [note Crusader](research_notes/Attentes%20communes%20des%20portages/crusader.md#L31-L35)). | Choisir REA avec diagnostic et versions épinglées, Ghidra direct, ou une autre analyse statique justifiée. Ne pas rendre un wrapper obligatoire sans besoin démontré. |
| **« Never run original » / exécution différentielle** | L’interdiction absolue est explicite dans **3/5** README (TIM, Minigolf, Jill) ; les deux Crusader prévoient des comparaisons DOSBox. Minigolf contient aussi une piste conditionnelle d’exécution isolée si autorisée, sans preuve que cela a eu lieu ([matrice des politiques](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L117-L117) ; [tension Minigolf](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L90-L90)). | Écrire la politique réelle : analyse statique seule, ou exception différentielle isolée et autorisée avec protocole, entrées/sorties et limites. Ne jamais écrire « jamais exécuté » si une comparaison a eu lieu ; ne pas vendre un runner privé comme reproductible public. |
| **Android et autres plateformes** | Android arm64 est documenté chez No Remorse, absent chez No Regret et non annoncé dans les quatre autres README retenus ; macOS et Windows 32 bits sont absents des workflows Crusader examinés ([note Crusader](research_notes/Attentes%20communes%20des%20portages/crusader.md#L117-L123) ; [note ensemble, Android](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L134-L134)). | Option à justifier par un besoin, un workflow et des tests propres ; ne pas l’hériter du seul voisin. |
| **Mode enhanced et ajouts** | Minigolf et No Remorse documentent un mode original ; Jill n’a pas de mode global équivalent et documente ses additions séparément. Un correctif Minigolf n’a pas d’interrupteur individuel malgré une formulation plus large ([note Minigolf/Jill](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L20-L20) et [L88-L88](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L88-L88) ; [mode original No Remorse](https://github.com/sebsebseb1982/crusader-no-remorse-decomp/blob/fa0c90039021fe0b23c4b9e9d91ee37d8e6f2c1a/enhancements.md#L1251-L1266)). | Option. Centraliser les ajouts, donner des valeurs par défaut proches de l’original lorsque possible, tester ce mode et documenter chaque exception au lieu de promettre un interrupteur universel. |
| **Réseau** | Le TCP/UDP déterministe de Minigolf est un ajout propriétaire, pas le DirectPlay/SIGS original ; ce n’est pas une attente transversale ([RECONSTRUCTION Minigolf](https://github.com/sebsebseb1982/3d-ultra-minigolf-recomp/blob/c639e0eadbe362241afe928732225e1c8369758f/docs/RECONSTRUCTION.md#L65-L74)). | Option avec protocole versionné, déterminisme, tests de sockets/scénarios et statut inter-machines réellement essayés. |
| **Traductions** | Minigolf a cinq langues de port ; les Crusader ne suivent que certains `port.txt` et excluent ailleurs les données traduites ; Jill n’a pas de système comparable dans les targets examinés ([note Minigolf/Jill](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L37-L37) ; [note Crusader](research_notes/Attentes%20communes%20des%20portages/crusader.md#L33-L33)). | Option. Définir les textes propres au port, leur relecture, la langue des assets fournis par l’utilisateur et l’interdiction de redistribuer images/voix extraites. |
| **Auto-update** | Présent dans les HEAD examinés, mais ajouté tardivement et souvent hérité ; il repose sur consentement, mode offline, staging et restauration. Le SHA-256 téléchargé avec l’archive détecte une corruption, pas une release malveillante ([note Minigolf/Jill](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L36-L36) ; [note TIM](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L64-L64) ; [note Crusader](research_notes/Attentes%20communes%20des%20portages/crusader.md#L43-L43)). | Option à justifier. Si retenue : consentement, `--offline`, URLs limitées, préservation de `data/`/`conf/`/saves/launcher, rollback testé et modèle de confiance explicite ; envisager une signature indépendante si nécessaire. |
| **Artwork et captures de jeu réel** | Plusieurs paquets PortMaster contiennent covers/captures avec une exception documentée, tandis que des textes « aucun fichier original » restent absolus ; les droits de redistribution ne sont pas établis par ces notices ([note Minigolf/Jill](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L85-L86) ; [note TIM](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L88-L97)). | Option seulement après revue de provenance/droits. Synchroniser README, CONTRIBUTING, notices, placeholders, métadonnées et packager ; préférer des créations propres au projet et ne copier aucun asset commercial. |
| **Skills d’agents** | `.agents/` est visible dans TIM/Minigolf/Jill, tandis que les Crusader ont une skill `.claude` très métier et pas de skill générale `.agents/` ; ces fichiers sont des ajouts récents ([note Crusader](research_notes/Attentes%20communes%20des%20portages/crusader.md#L49-L49) ; [inventaire des skills](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L135-L135)). | Option et moyen de travail, pas preuve de paternité ni de validation. N’ajouter une skill que pour un workflow réel et vérifier sa présence effective dans le dépôt. |
| **Maturité de validation** | Les statuts vont d’alpha ou early WIP à « playable » ou partie complète déclarée, sans couverture comparable ; les essais matériels et humains ne sont pas documentés uniformément ([matrice de maturité](research_notes/Attentes%20communes%20des%20portages/incredible%20machine%20et%20ensemble.md#L121-L129)). | Ne pas déduire la maturité du numéro de version, d’une CI verte ou d’une skill. Exiger une matrice de preuves et les limites non vérifiées pour chaque cible. |

## Les contradictions historiques imposent des garde-fous

| Anti-pattern à ne pas reproduire | Fait historique ou tension observée | Garde-fou [Recommandation] |
|---|---|---|
| **Confondre noms/tailles et SHA-256** | Minigolf possède un vérificateur hors ligne par digest, mais son runtime accepte des noms/tailles ; Jill calcule le SHA-256 des EXE, sans empreinte globale de tous les assets ([data_locator Minigolf](https://github.com/sebsebseb1982/3d-ultra-minigolf-recomp/blob/c639e0eadbe362241afe928732225e1c8369758f/src/core/data_locator.cpp#L110-L171) ; [data Jill](https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/blob/58b24f3379b5e6e8d2d04aff8f89ff9ee6d5a9bb/src/core/data.cpp#L101-L153)). | Décrire le périmètre exact du contrôle et tester un contenu différent de même taille. Ne jamais transformer une liste de hashes documentée en authentification runtime imaginaire. |
| **Recopier des comptes ou statuts obsolètes** | Minigolf conserve 13/13 dans une doc, 14/14 dans une autre et 14 entrées CMake ; No Regret affiche « 76 left » alors que son rapport dit zéro et que les sources ne contiennent plus de `TODO(regret)` ([comptes Minigolf](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L87-L87) ; [état No Regret](research_notes/Attentes%20communes%20des%20portages/crusader.md#L82-L83)). | Dater chaque affirmation avec commit, commande, résultat et skips ; régénérer ou revérifier les tableaux d’état avant publication. |
| **Dire « aucun asset » tout en livrant des captures commerciales** | Les exceptions PortMaster de Minigolf/Jill/TIM coexistent avec des formulations absolues dans README, contribution, placeholders ou sortie de package ; les droits explicites de redistribution ne sont pas établis ([contradictions artwork](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L85-L86)). | Une seule politique de droits, reprise partout, avec exceptions nommées et vérifiables. Ce rapport ne contient aucune capture ni aucun asset commercial. |
| **Distribuer du code traduit statiquement sans provenance** | Les pseudocodes sont exclus dans plusieurs projets, mais TIM suit une table générée depuis son exécutable et les Crusader tracent du code par `@orig` ; « pas de fichier original » ne suffit pas à qualifier ces dérivés ([export TIM](https://github.com/sebsebseb1982/the-incredible-machine-recomp/blob/4ace1ead00ee43408492cdcc2a86ddccdb0a1691/tools/analysis/export_part_table.py#L1-L28) ; [notices TIM](https://github.com/sebsebseb1982/the-incredible-machine-recomp/blob/4ace1ead00ee43408492cdcc2a86ddccdb0a1691/THIRD_PARTY_NOTICES.md#L15-L27)). | Ne pas publier pseudocode, code décompilé/traduit statiquement ou tables dérivées sans revue de provenance et de droits. Préférer une réécriture maintenable et documenter chaque fichier généré. |
| **Copier les liens personnels ou les assets d’un projet frère** | L’audit de référence écarte explicitement les liens de financement personnels, maps, menus, formats, adresses, hashes et artwork comme gabarits génériques ([REFERENCE](docs/REFERENCE.md#L108-L131)). | Recréer les éléments propres au nouveau jeu, enregistrer leur licence et ne recopier ni lien personnel ni hash ni asset. Ils sont volontairement absents de ce rapport. |
| **Laisser la politique de branches se contredire** | Les historiques contiennent branches/PR/merges, alors que les skills finaux de TIM/Minigolf/Jill imposent au mainteneur un mainline direct ; des CONTRIBUTING autorisent encore `--no-verify` pour urgence alors que les skills finaux disent de ne pas contourner les hooks ([note Minigolf/Jill](research_notes/Attentes%20communes%20des%20portages/minigolf%20et%20jill.md#L89-L101) ; [skill TIM](https://github.com/sebsebseb1982/the-incredible-machine-recomp/blob/4ace1ead00ee43408492cdcc2a86ddccdb0a1691/.agents/skills/development-practices/SKILL.md#L8-L53)). | Pour le mainteneur, privilégier le mainline direct (`master`/`main`) en petits commits verts, avec PR pour contributeur externe ou exception documentée ; aligner guide, hooks, releases et skills. Ne créer un commit et ne pousser que sur autorisation. |
| **Déclarer « playable » ou « testé sur matériel » sans preuve** | Jill distingue démarrage muOS et absence de full trial ; TIM déclare une alpha sans partie humaine complète ; un cross-build ou une inspection ELF ne démontre pas l’exécution ([Jill PortMaster](https://github.com/sebsebseb1982/jill-of-the-jungle-recomp/blob/58b24f3379b5e6e8d2d04aff8f89ff9ee6d5a9bb/tools/portmaster/port/README.md#L1-L10) ; [TIM README](https://github.com/sebsebseb1982/the-incredible-machine-recomp/blob/4ace1ead00ee43408492cdcc2a86ddccdb0a1691/README.md#L66-L72)). | Exiger cible, commit, OS/firmware/modèle, date, type d’essai, scénario, logs et limites. Séparer « compilé », « démarre », « jouable », « partie complète » et « validé sur matériel ». |
| **Laisser la configuration de release contredire sa documentation** | No Remorse documente une règle de breaking change différente de son `.releaserc.json`, tandis que No Regret configure `major` ([configuration NR](https://github.com/sebsebseb1982/crusader-no-remorse-decomp/blob/fa0c90039021fe0b23c4b9e9d91ee37d8e6f2c1a/.releaserc.json#L5-L13) ; [guide NR](https://github.com/sebsebseb1982/crusader-no-remorse-decomp/blob/fa0c90039021fe0b23c4b9e9d91ee37d8e6f2c1a/docs/RELEASING.md#L5-L12) ; [configuration NG](https://github.com/sebsebseb1982/crusader-no-regret-decomp/blob/eeaf67d2e9adcc9ff46d1da5bd292c0e57919d70/.releaserc.json#L5-L13)). | Choisir la règle SemVer du nouveau projet, la tester et aligner semantic-release, tags, archives, updater et RELEASING. |

## Définition de « terminé » par tranche verticale

Répéter cette checklist pour **chaque** périmètre borné (format, mécanisme, menu, épisode ou fonctionnalité). Une case cochée doit renvoyer à une preuve dans le dépôt ou à un résultat daté, pas à une intention. C’est la définition de « terminé » proposée pour le prochain port, pas un rituel observé à l’identique dans les cinq projets.

### 0. Inspecter et geler les entrées

- [ ] Lire l’existant : arborescence, README, docs, CMake, sources, tests, workflows, hooks, skills et historique pertinent ; distinguer travail déjà présent et hypothèses.
- [ ] Écrire le jeu, les éditions, les fichiers requis/optionnels, leurs SHA-256 complets et la portée exacte de leur vérification.
- [ ] Enregistrer la provenance et les droits des entrées, constantes dérivées, outils et assets ; lister les inconnues au lieu de les combler par copie.
- [ ] Geler les cibles, options, oracles de comparaison et la politique d’exécution de l’original avant d’implémenter.
- [ ] Vérifier qu’aucun EXE, ISO, sauvegarde, asset extrait, pseudocode ou sortie REA/Ghidra n’est suivi ou packagé.
- [ ] Identifier les dépendances à d’autres jeux ou ports et décider si elles servent à l’exécution, aux tests ou seulement à l’analyse.

**Sortie attendue :** une fiche d’entrées et de droits versionnée, avec les inconnues et les choix de cibles explicitement assumés.

### 1. Établir la preuve et le format

- [ ] Épingler les outils/versions d’analyse et les hashes des entrées analysées.
- [ ] Conserver localement offsets/VA, xrefs, assembleur et pseudocode utiles, avec leur édition source.
- [ ] Documenter le format, ses limites, les valeurs inconnues et la frontière entre comportement original et ajout.
- [ ] Écrire un lecteur borné qui rejette les entrées tronquées, les débordements, les allocations excessives et les entrées hostiles.
- [ ] Tracer tout fichier généré ou tableau dérivé et ne pas le présenter comme une ressource originale neutre.

**Sortie attendue :** une spécification de format reliée à des preuves statiques et à un lecteur sûr.

### 2. Prouver le décodeur sans données commerciales

- [ ] Ajouter des fixtures synthétiques valides, vides, tronquées, malformées et hostiles.
- [ ] Exécuter les tests unitaires et les tests de rejet sans copie du jeu.
- [ ] Prévoir un skip explicite des tests sur données réelles absentes et documenter comment les activer localement.
- [ ] Ajouter fuzzing ou sanitizers si le risque du format le justifie, sans les présenter comme une couverture de fidélité.
- [ ] Ne pas confondre un décodeur ou une visionneuse avec une fonctionnalité de jeu terminée.

**Sortie attendue :** des résultats de tests reproductibles sans données privées, avec les skips visibles.

### 3. Faire passer la tranche sans interface (headless) puis dans le vrai appelant

- [ ] Exercer la simulation ou le menu avec une horloge et des entrées contrôlées, sans écran ni son temps réel.
- [ ] Ajouter un scénario déterministe, une trace ou un oracle de comparaison adapté au jeu.
- [ ] Connecter un vrai appelant C++ et vérifier que la couche plateforme n’inverse pas les dépendances.
- [ ] Comparer avec l’oracle choisi : démos, film, solutions scriptées, DOSBox ou autre méthode explicitement autorisée.
- [ ] Écrire les différences observées et les cas non comparés avant de déclarer la tranche terminée.

**Sortie attendue :** une tranche utilisable par le jeu, une trace de validation et une liste de limites.

### 4. Construire et packager les cibles choisies

- [ ] Compiler et exécuter CTest sur les runners Windows et Linux retenus ; distinguer build, tests et essai de jeu.
- [ ] Vérifier les options et dépendances épinglées, les avertissements et les includes SDL réels.
- [ ] Produire les archives et `SHA256SUMS` ; tester leur contenu et leur reproductibilité lorsque c’est une exigence.
- [ ] Pour PortMaster ou une autre cible optionnelle, appliquer sa propre checklist : allowlist, ELF, lanceur, licences et essai matériel distinct.
- [ ] Ne pas déduire le lancement ou la jouabilité d’un cross-build, d’une inspection ELF ou d’un smoke test.

**Sortie attendue :** des artefacts inspectés et une preuve séparée pour chaque niveau d’exécution.

### 5. Documenter, contribuer et rapporter les limites

- [ ] Mettre à jour README, différences connues, matrice versions/cibles, guide de build/test et notices de droits.
- [ ] Aligner Conventional Commits, semantic-release, politique de branches, hooks et documentation.
- [ ] Consigner les commandes réellement lancées, leur commit/date/OS, les échecs et les skips ; ne pas copier de compte ancien.
- [ ] Reporter séparément partie automatique, partie humaine, audio/manette/réseau et essai matériel, avec preuves et limites non résolues.
- [ ] Ne pas employer « fidèle », « playable », « complet » ou « testé sur matériel » au-delà des preuves disponibles.
- [ ] Faire relire les affirmations de droits et de statut par une personne habilitée lorsque le projet l’exige.

**Sortie attendue :** une livraison documentée dont le statut et les limites peuvent être revérifiés.

## Contexte à copier dans le prochain dépôt

Le bloc suivant est un **gabarit de consigne**, pas une description de l’état d’un jeu. Remplacer les placeholders et supprimer les options non retenues.

```text
CONTEXTE DU PORT — {{JEU}} — {{DATE_DU_CADRE}}

1. Mission et existant
Tu participes à la reconstruction/réimplémentation de {{JEU}} dans {{DEPOT}}.
Commence par inspecter l’existant : arborescence, README, documentation, CMake,
sources, tests, workflows, hooks, skills et historique pertinent. Ne présume pas
que ce gabarit décrit ce qui existe déjà et n’écrase pas le travail présent.

2. Entrées gelées avant le code
Jeu et éditions : {{EDITIONS}}.
Fichiers requis : {{FICHIERS_REQUIS}}.
Fichiers optionnels : {{FICHIERS_OPTIONNELS}}.
SHA-256 et portée de vérification : {{EDITIONS_ET_SHA256}}.
Emplacement local des données légales : {{DATA_DIR}}.
Provenance/droits et exceptions : {{PROVENANCE_ET_DROITS}}.
Cibles : {{CIBLES}}. Options retenues : {{OPTIONS}}.
Stack technique : {{STACK_TECHNIQUE}}.
Licence et notices retenues : {{LICENCE_ET_NOTICES}}.
Oracle de fidélité : {{ORACLE_DE_COMPARAISON}}.
Politique d’exécution de l’original : {{POLITIQUE_EXECUTION_ORIGINAL}}.
Politique Git : {{BRANCHE_ET_COMMITS}}.
Commandes de build/test de référence : {{COMMANDES_DE_TEST}}.
Limites déjà connues : {{LIMITES_CONNUES}}.

Gèle ces entrées et liste les inconnues avant d’écrire du code. Ne copie jamais
les hashes, assets, liens personnels de financement ou données d’un autre jeu.
N’ajoute aucun EXE, ISO, fichier commercial, save, asset extrait, pseudocode ou
sortie REA/Ghidra dans le dépôt Git ou les packages ; protège aussi les
répertoires croisés.

3. Méthode et architecture
Privilégie une réimplémentation traçable, pas un simple empaquetage. Pour chaque
routine/module, relie édition, offsets/xrefs, preuve, code réécrit, ajouts et écarts.
Utilise {{STACK_TECHNIQUE}} avec une architecture en couches, un cœur sans SDL,
des lecteurs bornés et des outils d’analyse/données séparés. Vérifie les includes
réels plutôt que de recopier une affirmation d’architecture.

La politique d’exécution est {{POLITIQUE_EXECUTION_ORIGINAL}}. Si une exécution
différentielle isolée et autorisée est permise, documente son protocole et ses
résultats ; ne dis jamais « original jamais exécuté » si ce n’est pas exact.

4. Tranches verticales obligatoires
Travaille par petits périmètres et, pour chacun, suis l’ordre :
preuves → format documenté → décodeur borné → tests synthétiques (valides,
tronqués, malformés, hostiles) → vérificateur headless → vrai appelant C++ →
comparaison avec {{ORACLE_DE_COMPARAISON}} → limites écrites.
Une compilation, un décodeur ou une visionneuse ne suffit pas à dire « terminé ».

5. Tests et cibles
Exécute les tests synthétiques sans données commerciales. Les tests sur données
réelles sont optionnels et doivent être ignorés explicitement (skip) si
{{DATA_DIR}} est absent. Lance les builds/tests des cibles retenues : {{CIBLES}}.
Pour chaque résultat, consigne commande, commit, date, OS/cible, réussites,
échecs et skips. N’ajoute PortMaster, REA, Android, enhanced, réseau,
traductions, auto-update, artwork réel ou skills que si ces options sont retenues
dans {{OPTIONS}}, avec leurs propres preuves. Si l’auto-update est retenu :
consentement, mode offline, préservation de data/conf/saves/launcher, staging et
rollback ; un checksum n’est pas une signature.

6. Droits, documentation et statut
Fournis ou mets à jour README, CONTRIBUTING, RELEASING, LICENSE et
THIRD_PARTY_NOTICES, ainsi que les docs reconstruction/formats/validation utiles.
Documente les différences connues et les droits de chaque asset tiers. Aligne
Conventional Commits, semantic-release, {{BRANCHE_ET_COMMITS}}, hooks et docs.
Fais de petits commits verts ; ne crée de commit et ne pousse que sur autorisation.

7. Réponse attendue
À chaque tranche, rends : fichiers modifiés, preuves obtenues, commandes et
résultats réels, tests non lancés, différences connues et limites non résolues.
Tiens une matrice par cible : compilé / testé / lancé / partie automatique /
partie humaine / matériel (modèle, firmware, commit, date, logs).
| Cible et édition | Build/tests : commande, commit, date | Lancé | Partie auto | Partie humaine | Matériel et preuve | Limites |
|---|---|---|---|---|---|---|
| {{CIBLE_ET_EDITION}} | {{RESULTATS_DATES}} | {{PREUVE_OU_NON_TESTE}} | {{PREUVE_OU_NON_TESTE}} | {{PREUVE_OU_NON_TESTE}} | {{MODELE_FIRMWARE_LOGS}} | {{LIMITES}} |
Ne déclare jamais « playable », « complet », « fidèle » ou « testé sur matériel »
sans preuve correspondante. Signale explicitement tout point non vérifié.
```

## Conclusion

Ce référentiel déplace la question « quelles fonctionnalités copier ? » vers **« quelles preuves pourrons-nous reproduire ? »**. Cette inversion permet de réutiliser l’outillage sans hériter des angles morts documentaires ni des statuts non vérifiés des projets voisins.

Pour le prochain dépôt, le premier livrable utile n’est donc pas du code : c’est la fiche des entrées, des droits et des oracles, suivie d’une tranche sans interface mesurable. Les options ne seront ajoutées qu’avec leur propre critère de sortie, et toute limite non résolue restera visible dans la livraison.
