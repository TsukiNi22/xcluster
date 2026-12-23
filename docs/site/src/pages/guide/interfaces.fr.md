+++
title = "Les interfaces"
summary = "Terminal, fenêtre, page web et téléphone : les mêmes sessions partout, synchronisées."
section = "guide"
order = 30
keywords = "supervisor superviseur instances update terminal tty fenêtre gui qt page web téléphone android application headless serve cœur partagé hub grille tableau"
+++

Chaque interface est une vue d'un seul **cœur** (`xcluster serve --linger`, lancé par le premier terminal ou la première fenêtre). Plusieurs terminaux, fenêtres, pages web et téléphones peuvent être ouverts en même temps, synchronisés : mêmes sessions, prompts, questions et notices (`[ui] shared_core`, activé). En fermer une laisse les autres ; la dernière fermée arrête le cœur, sauf si le [service d'arrière-plan](page:settings#service) est le cœur.

## Terminal {#terminal}

`xcluster` dans un terminal (ou `--tty`). Construit avec FTXUI : une liste de sessions, la conversation, des panneaux, des fenêtres, la souris (clic, glisser pour sélectionner, molette) et les touches de [la page des touches](page:keys).

- Dispositions (`F2`, `--layout`) : `list` (liste plus panneau actif) et `grid` (chaque session dans une cellule ; les flèches passent d'une cellule à l'autre sur un prompt vide, `Shift+Entrée` / `Alt+O` en ouvre une). Voir [Dispositions](page:layouts).
- `Alt+G` ouvre la [vue graphe](page:taxonomy#graph) : la session globale au milieu, les sessions autour.
- `Alt+V` (Ctrl+K *Vision*, `/vision`, 3.5.0) ouvre la **vue vision** : les compteurs et l'avancement global, puis une carte par projet rangée en groupes, ce qui compte d'abord : *needs you* (une permission ou une question), *working*, *steps left*, puis *idle* et *done* sur une ligne chacun. Une carte dit son état (signe, mot, couleur du thème), son avancement, ce qui est demandé, l'étape en cours et la suivante, son résumé et ses sessions par leur nom. Construite par le code seul : 0 token. Dans le terminal (3.23.0) : 1 à 3 colonnes selon la largeur, les flèches choisissent une carte, `Entrée` ouvre son détail (toutes les étapes, les résumés, les sessions, les fichiers changés) puis va à la session choisie, `t` montre la frise, une ligne par projet (`✓` fait, `─` travaillé, `▶` en cours, `···○` à venir), `Échap` revient ou ferme ; un clic choisit, un second ouvre, la molette défile. La fenêtre et la page web montrent les mêmes groupes dans le même ordre, **dessinent** la frise (SVG, 3.6.0) et ajoutent la vignette de la dernière image faite dans le projet (png, jpg, webp, gif ou svg jusqu'à 3 dossiers de profondeur). Quand un projet a changé et que la vue est ouverte, un petit modèle (Haiku) écrit son résumé en une phrase en arrière-plan (en cache, 30 par jour au plus, jamais vue fermée) ; la carte dit *summary coming…* en attendant.
- Un **badge par type de session** (3.5.0) : racine `◆`, global `◈`, sous-global `◇`, sous-session `▹`, annexe `◌`, chacun dans sa couleur, dans la liste et l'en-tête.
- `☾ awake` dans l'en-tête quand *Run while asleep* est activé (`/awake`, Ctrl+K) : l'ordinateur ne se met pas en veille (inactivité, menu veille, capot) tant qu'une session travaille ; sur batterie sous 20 %, il se met en veille comme d'habitude.
- `Ctrl+T` ouvre le formulaire de nouvelle session : dossier, type, parent, nom, backend (un dossier vide : une session neutre dans un dossier scratch). Voir [Arbres de sessions](page:session-trees#new).
- La liste et la grille montrent une barre d'en-tête par arbre et le groupe **Annexes** en bas.
- Le terminal reste au premier plan : `Ctrl+Z` est « annuler » dans le prompt, jamais une suspension.
- Les images de la transcription demandent `chafa` ou ImageMagick (`magick`).
- La **vue traduite** (3.13.0, [language]) : les réponses en anglais, les titres et les questions d'une popup montrés dans votre langue avec une étiquette discrète `(translated en→fr)` ; Ctrl+K *Original* remontre les originaux. La fenêtre et la page web montrent la même étiquette : cliquez-la pour l'original. Voir [Réglages](page:settings#language).

## Fenêtre {#window}

`xcluster --gui` (compilée quand Qt6 Widgets est trouvé) : les mêmes fonctions dans une fenêtre native avec onglets, un en-tête par session, des dialogues de réglages et un graphe hub. `xcluster -g --tty-mode` montre l'interface terminal dans la fenêtre (`[ui] gui_mode = tty` le garde). Le service l'ouvre quand vous dites la phrase de réveil.

## Page web {#web}

Ouvrez l'accès web (réglages *Web*, la palette *Web access: open*, `xcluster web on` ou `--web`) et un navigateur du même réseau pilote xcluster : sessions, transcriptions, prompts, Stop, permissions et questions, nouvelles sessions, réglages.

- **Vues** (les mêmes cinq dans le terminal, la fenêtre, la page et l'app ; chaque démarrage sur la liste) : *List*, *Grid* (une tuile par session, Tasks en dernier), *Graph* (global, puis les catégories / sous-globales de la [taxonomie](page:taxonomy), puis les sessions), *Hub* (toutes les sessions autour de global) et *Tree* (sessions par dossier).
- **Entrer** : https avec un certificat de votre propre autorité (approuvée une fois par appareil depuis la page de connexion, plus d'avertissement ensuite), un **code à 6 chiffres** qui change à chaque ouverture, puis **votre accord** sur l'ordinateur (*Allow*, *Allow and trust*, *Deny*). Les appareils de confiance reviennent seuls.
- **Mode terminal** : le bouton ⌨ lance un vrai `xcluster --tty` pour cet appareil dans le navigateur.
- **Hors du réseau local** : `[web] remote = tailscale` (recommandé) ou `router`. Voir [Sécurité](page:security).
- **Docs** : cette documentation est servie par le cœur sur `/docs` et s'ouvre dans un panneau avec `Ctrl+K` puis *Docs*. Sans l'accès web, `xcluster docs serve [port] [lan]` la sert seule, en lecture seule (port 8790, cet ordinateur seulement sauf avec `lan`).

Par défaut seules les adresses privées des sous-réseaux de votre ordinateur sont servies, et depuis la page on ne peut ni ouvrir un shell ni changer les réglages web sans l'avoir autorisé (voir [Sécurité](page:security)).

## Téléphone {#phone}

Tout navigateur de téléphone convient. Sur Android la page propose une **application** (`/app.apk`) : la même page dans une coque légère qui fait confiance à votre ordinateur une fois, affiche les notifications du bureau et peut utiliser le micro. Voir [Notifications et application téléphone](page:notifications-apk). iPhone : la page du navigateur, avec les étapes du certificat sur la page de connexion.

## Mode simple {#simple}

`xcluster --simple` (ou `--ipad-kid`) ouvre une interface plus calme dans chaque interface, en anglais ou en français (`[ui] language`) ; `[ui] mode = "simple"` la garde. L'accueil montre d'abord ce qui vous attend (questions et permissions, à répondre sur place), puis une carte par aide (session) avec ce qu'elle fait en mots simples, son état et son temps ; une carte ouvre sa conversation avec le prompt habituel (`/`, `::`, `@`). Une tuile *Nouvelle tâche* s'adresse à l'assistant, qui décide comment répartir le travail. Ses réglages ont six pages : *Général* (langue, apparence, notifications, retour à l'interface classique), *Compte & fournisseur*, *Assistant* (comment il répartit le travail, quelle intelligence, quoi demander avant, aides en même temps), *Téléphone* (l'accès web et son QR code), *Raccourcis*, *À propos* (version, documentation, tous les réglages). `F10` ouvre les statistiques.

## Instances indépendantes {#instances}

Une instance indépendante est un xcluster à part : ses sessions, sa session globale, son cœur ; rien de partagé avec le principal sauf les réglages (pas d'accès web).

- Dès qu'il en existe une, un `xcluster` nu (terminal ou fenêtre) demande **laquelle** avant de démarrer quoi que ce soit : la principale en premier et présélectionnée (`Entrée`), puis chaque indépendante (`1`-`9`) avec son dossier, lancée ou arrêtée, son mode autonome et sa dernière utilisation, puis `n` pour une nouvelle ; `d` supprime une instance arrêtée. Avec la principale seule, rien n'est demandé.
- `[ui] start_instance` (page des réglages, *Start: which instance*) : `ask` (par défaut), `main` (jamais demandé), `last` (la dernière ouverte). `[ui] start_menu = false` ne demande rien non plus.
- `xcluster --instance <nom>` (ou `main`) va directement à celle-là, commandes sans interface comprises (`xcluster list --instance studio`). Le service, les scripts, `serve` et un démarrage sans terminal ne demandent rien et prennent la principale.
- Depuis une interface lancée : palette (`Ctrl+K`), *Switch instance* ; ce qui tourne sur celle que tu quittes continue en arrière-plan.

## Superviseur {#supervisor}

`xcluster --supervisor` (ou `s` dans le menu de départ) montre d'un coup d'œil chaque xcluster de cet ordinateur : le principal et chaque instance indépendante, en marche ou arrêtée avec des sessions gardées. Chacun affiche sa version, ses sessions comptées par état (au travail, inactives, en attente de vous, en arrière-plan, en file, en erreur), son accès web et sa mise à jour ; `F2` ajoute le détail (chaque session avec son état, ses prompts en file, ses agents, ♨, son modèle).

- `Entrée` une popup de ce qu'il faut faire (ouvrir, mettre à jour, forcer, arrêter, démarrer ; les risqués redemandés) ; `u` / `U` mettre à jour un / tous ; `f` / `F` forcer ; `s` / `S` arrêter / démarrer ; `w` son accès web ; `F9` ses réglages web et ses appareils ; `P` les performances de l'ordinateur (CPU, RAM, GPU / VRAM, disque) ; `F1` les touches ; `D` ses appareils (cocher, expulser, bannir, débannir, ne plus faire confiance, autoriser) ; `c` ou un clic copie le code ; un glisser à la souris copie ce qu'il sélectionne ; `q` / `Ctrl+C` quittent.
- Des visages comme ceux des sessions (`>_<` au travail, `•_• !` vous attend, `-_-` inactif, `z_z` arrêté), `◆` principal / `◇` indépendant ; en dessous, **les autres agents de l'ordinateur** (Claude Code, Codex, OpenCode, Qwen, Gemini, Aider, Ollama dans leurs propres terminaux), un point coloré pour leur état ; Entrée en ouvre un dans xcluster en copie.
- Un appareil qui demande l'accès web apparaît aussitôt ; l'accès web se ferme quand le superviseur quitte (ou plante) ; arrêter un xcluster ne ferme jamais le superviseur.
- Il relance de lui-même un binaire plus récent dès qu'il est installé.
- **Son accès web** est un cœur à part sur `[web] supervisor_port` (8788) : la page et l'app connectées montrent le superviseur (cartes, Détails, Mettre à jour / Forcer / Arrêter / Démarrer, Tout mettre à jour / Tout forcer) au lieu des sessions ; ses actions ne sont acceptées que depuis cet accès.
- La fenêtre (`--supervisor -g`) montre la même liste en arbre avec ses boutons.

## Sans interface {#headless}

`xcluster serve` lance le cœur sans interface. Tout est alors piloté par les commandes headless (`list`, `send`, `spawn`, `allow`, `task`, `schedule`, `web`... avec `--rtk` pour une sortie compacte faite pour une IA, `--json` brut) et par le serveur MCP. Voir le [protocole](page:protocol).
