+++
title = "Rappels, questions et MCP"
summary = "Comment les réponses reviennent, comment les questions des agents sont traitées, le serveur MCP et sa page de réglages."
section = "concepts"
order = 100
keywords = "rappel réponse mcp serveur questions askuserquestion permission revue chat réponses globale mcp_tools serveurs personnalisés job tâches"
+++

## Rappels {#callbacks}

Rien dans xcluster n'interroge en boucle. Quand la session globale envoie un prompt (`session_send`, `session_spawn`, une tâche, un travail), le résultat **lui revient** sous forme d'un message qu'elle peut lire :

| Message | Quand |
|---|---|
| `[reply from <nom> (<id>)] ...` | une sous-session a fini le tour lancé pour la session globale |
| `[reply from ...]` avec une note | un tour ultérieur que l'agent a lancé lui-même, quand une tâche d'arrière-plan se termine - ou que xcluster l'a réveillé avec la `<task-notification>` de sa commande finie, un résultat `[job ...]` / `[tasks]` : son vrai résultat après une réponse « j'attends mon build » (cette réponse notée « its background still runs ») |
| `[closed: ...]` / `[stopped: ...]` | la session a été fermée avant de répondre / son agent s'est arrêté : aucune réponse ne viendra |
| `[error from ...]` | une erreur d'API (une limite, la limite hebdomadaire...) |
| `[interrupted: ...]` | un tour interrompu ou un agent qui s'est arrêté |
| `[job jN finished\|failed\|killed]` | un travail ajouté par `jobs_add`, avec code, durée, fin de sortie |
| `[tasks] ...` | le résultat d'une tâche, à la sous-session qui l'a mise en file |
| `[form "<titre>" (<id>) filled by the user] {...}` | un formulaire d'affichage que vous avez envoyé |

Le rappel dû va avec son tour : un tour de l'utilisateur qui se termine pendant que le prompt de la session globale attend dans la file n'est pas sa réponse. Il n'est pas perdu quand la session prévenue est absente un instant (elle redémarre) : retenté pendant deux minutes, puis une notice. Un shell ou un agent d'arrière-plan qui se termine ou qui est tué est aussi une ligne de la conversation, sa dernière sortie gardée dans son journal (`F7`), même si aucun modèle n'en dit rien. Une tâche d'arrière-plan qui se termine pendant un autre tour (celui de l'utilisateur, un réveil de keep warm) fait de la fin de ce tour son résultat ; `[stopped: ...]` vient aussi après la réponse quand quelque chose tournait en arrière-plan, et nomme ce qui s'est arrêté avec l'agent ; `[status from <nom> (<id>)] ...` : une sous-session qui dit quelque chose maintenant, avant la fin de son tour (son outil `report_status`, un toutes les 30 s).

Ce qu'aucune session ne peut dire (un processus extérieur, un déploiement, une heure) a son propre réveil : `task_add` avec `on_event` et `schedule_add` ; les prompts système disent aux agents d'en demander un plutôt que de promettre de regarder plus tard. La fin d'un tour réveillé ainsi (une planification, une tâche qu'une session s'est donnée) va à ceux qui suivent la session, comme une tâche d'arrière-plan terminée.

`reply: false` désactive un rappel. Les tests `callbacks.sh` et `send_prompt.sh` vérifient le comportement avec un faux `claude`.

## Questions des agents {#questions}

Un agent peut poser une question (`AskUserQuestion` de Claude Code, même en `bypassPermissions`). Elle s'affiche en **fenêtre** sur la session montrée, dans toutes les interfaces : une question à la fois avec ses options, `1`-`9` pour choisir, Entrée pour valider, `Other` pour taper, Échap pour décliner ; plusieurs choix se cochent avec Entrée ou Espace (Entrée sur **Other** aussi : elle le coche / décoche, sans passer à la suite), et une ligne **Next →** après `Other` (*Review →* / *Submit →* sur la dernière question, comme Claude Code) passe à la suite en gardant les coches. Ce qui est écrit dans **Other** reste sans Entrée, dans chaque interface : une flèche ailleurs, une autre question et retour, la page redessinée ; ce n'est une réponse qu'une fois validé.

- **Une à la fois pour tout le cluster**, partagée par touches, souris, voix et page web. La question d'une sous-session s'affiche sur la session globale (`[sessions] questions_to_global`, activé) avec la vue propre de la sous-session grisée.
- **Revue** : après la dernière question toutes les réponses s'affichent sur une page : *Submit*, *Cancel*, ou retour pour corriger.
- **Chat about this** (`Alt+C`, un bouton, un champ) : discuter de la question avec un petit modèle (`[sessions] chat_model` : vide haiku pour Anthropic, `session` le modèle de la session, ou `<fournisseur>/<modèle>`) sans toucher à la conversation (ni fork, ni reprise) : un appel par message avec les questions, les derniers messages de la session et du chat, jamais toute la conversation ; réponses courtes (6 lignes au plus), sa ligne `✻ thinking… 8s · ↓ 120 tokens` pendant qu'une réponse arrive (ses tokens au fil du flux) ; partagé par les interfaces. Quand vous lui demandez de remplir (*remplis-les*, *coche la deuxième*), il coche des options, écrit sur **Other** et ouvre une question ou la revue - sans jamais envoyer : la première fois il demande (`⚠ the chat would fill: ...`, `Alt+Y` autorise et s'en souvient pour ces questions, `Alt+D` ignore, redemandé la fois suivante ; **Allow** / **Ignore** dans la fenêtre et la page).
- **Une session entière dessus** (`Alt+S`, un bouton **Session**) : une nouvelle session avec le modèle de la session qui demande, les questions, ses derniers messages et le chat dans son premier prompt - tableaux, code, images, sans limite de longueur - chargée de vous aider à choisir, jamais d'y répondre elle-même ni de modifier des fichiers. Jamais un fork ; la question attend votre réponse.
- **Comme le prompt** (terminal) : **Other** et le chat sont l'éditeur du prompt directement dans la fenêtre - complétion des `@fichiers`, `/skills`, `::sessions` (sa liste sous le champ), couleurs, longs collages et images du presse-papiers (`Ctrl+V`) en blocs, `Alt+Entrée` pour une nouvelle ligne, `Ctrl+E` le champ dans `$EDITOR`. Le prompt tapé avant attend de côté et revient une fois le champ quitté ; un champ quitté garde ses blocs. La réponse reçoit les textes collés en entier et les images par leur chemin.
- **Jamais bloquante** : la fenêtre ne prend que ses propres touches. Les touches de xcluster marchent toujours par-dessus (`F9` les réglages, `Ctrl+T` une nouvelle session, `Ctrl+N` / `Alt+P` une autre session, `Alt+G` le graphe, `Ctrl+K` la palette...), tout comme un clic en dehors dans le terminal ; la question attend et sa fenêtre revient tant que sa session est montrée. **Later** (`Alt+Q`, un bouton dans la fenêtre et la page web) la met de côté : une pastille `? <nom> asks` dans la barre (la fenêtre : sous la transcription), `Alt+Q` ou un clic la ramène de n'importe quelle session, et elle revient d'elle-même une fois sa session quittée puis remontrée. Le dialogue de la fenêtre n'est pas modal : la fenêtre derrière reste utilisable pendant qu'il est ouvert.
- **La session globale répond** à votre place quand vous appuyez sur `Ctrl+G` (terminal), *Global answers* (fenêtre, page web, notification) ou dites *la globale* : elle choisit d'après la conversation, le projet et la carte de votre ordinateur et vous dit ce qu'elle a répondu. `[sessions] global_answers` (désactivé) lui fait connaître les questions et choisir seule.
- **À la voix** : un numéro ou le libellé d'une option, *next*, *back*, *other ...*, *cancel*.
- **Pas de limite de 4** (`[agent] questions`, `xcluster` par défaut) : les agents du driver claude posent leurs questions avec l'outil `ask` du MCP de xcluster au lieu d'`AskUserQuestion` (qui leur est retiré), dans la même fenêtre, avec autant de questions et d'options que le choix le demande. `[agent] question_count` (8) et `question_options` (12) sont vos tailles (0 : sans limite) : elles sont données à l'agent dans la description de l'outil et dans son prompt système (une section « Questions to the user » : jamais `AskUserQuestion`, même quand un skill le nomme), et une question trop grande est refusée avec la raison pour qu'il la repose plus petite. La liste des options défile (`1`-`9`, `0` pour la dixième), l'appel de l'agent attend le temps qu'il vous faut (`MCP_TOOL_TIMEOUT` et `CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT` : un jour sauf s'ils sont définis, et un signe de vie chaque minute : Claude Code ne l'abandonne jamais comme muet), un tour arrêté ferme la fenêtre ; les mêmes questions reposées par l'agent pendant que leur fenêtre attend continuent dans cette fenêtre, ce que vous avez choisi et écrit gardé. **Un redémarrage ou une mise à jour** de xcluster ne perd rien : les questions en attente sont gardées dans `asks.json` avec leur fenêtre (réponses, texte sur Other, chat), rouvertes dès que leur session tourne, et vos réponses partent à la session en prompt - elle continue sans les reposer. `questions = "claude"` redonne `AskUserQuestion` (4 questions de 2 à 4 options).
- **Aperçus** sur chaque option : une option sans aperçu montre son libellé et sa description entière dans le panneau d'aperçu.

Le **contrôle de sécurité de Claude Code** (une suppression qu'il ne sait pas résoudre) ne peut être approuvé que par une personne : une sous-session en `bypassPermissions` le demande à la session globale (`bypass_to_global`, activé), qui vous demande en cas de doute.

## Le serveur MCP {#mcp}

La session globale dispose du serveur MCP `xcluster mcp`, dont les outils sont listés dans la [référence des outils MCP](page:mcp-tools) (générée depuis le code). Une sous-session du pilote claude en reçoit un plus petit (`task_*`, `schedule_*`, outils de travaux) limité à ce qu'elle a créé.

**Réglages > MCP** (`F9 > MCP`) liste chaque outil avec ce qu'il fait et un interrupteur (`[mcp_tools] <outil> = false` : refusé aussitôt avec un message, absent de sa liste d'outils à son prochain démarrage), et les **serveurs MCP personnalisés** qu'elle reçoit aussi (`[mcp] servers` : `"nom: commande args"` pour un programme local ou `"nom: https://url"`), écrits dans sa config MCP à son prochain démarrage. Ajouter un serveur est un réglage protégé, confirmé à la sauvegarde.

Les outils sont autorisés sans demande (`--allowedTools mcp__xcluster`) ; ce qu'ils peuvent faire est borné : voir [Sécurité](page:security#global).

**Des réponses gardées petites.** Chaque réponse tient dans un budget pris sur ce qui reste du contexte de la session qui demande (un dixième, de 1,5k à 8k tokens ; 6k quand il est inconnu) : au-delà, les plus grandes listes sont raccourcies (la fin d'un transcript gardée), puis les plus longs textes coupés, et un second bloc dit ce qui a été coupé, ce que ça pesait, le contexte de l'appelant et comment demander moins. `answer_tokens: N` fixe un autre budget, `full: true` donne la réponse entière. `session_list` donne chaque session en bref (`detail: true` pour tous les champs) ; `session_transcript` et `session_messages` prennent `query` (chaque mot, sans casse), `kinds`, `from` / `count` et `max_chars` (2000 par défaut) ; `search` prend `session`, `limit` et `max_chars`. `summarize` fait lire par un petit modèle (haiku pour Anthropic, sans outil, rien gardé) une session, une conversation d'un autre agent, un fichier ou un texte et en rend l'essentiel ; `session_context` avec `summarize: true` briefe une session avec cet essentiel au lieu de jusqu'à 60k caractères. Les sous-sessions ont aussi `summarize` (fichiers et textes).

**Mode code** (`[mcp] code_mode` : `auto` par défaut, `on`, `off` ; **Réglages > MCP**). L'outil `execute` lance un script Python qui appelle les outils et seul ce qu'il affiche revient : `xc("outil", **args)` donne la réponse entière d'un outil de xcluster en données, `call("serveur", "outil", **args)` atteint un serveur personnalisé (un petit client MCP, stdio et HTTP), `pmap(serveur, outil, [args, ...])` en lance plusieurs à la fois (une `ToolError` à la place de chaque échec) ; un second bloc dit les appels, ce que le script a lu et ce qu'il a affiché. `search_tools` trouve un outil et ses arguments (avec le poids de ses réponses). Activé, seuls quelques outils restent directs - une base (`ask`, `session_send`, `session_spawn`, `session_status`, `session_wait`, `notify`) et ceux appris (appelés seuls, petits) - les autres passent par `execute`.

| | Ce qui décide |
|---|---|
| auto, activé | ses derniers tours avec ces outils ont fait 3+ appels ou reçu une grosse réponse (4k tokens), des scripts économiseraient un quart de ce qu'ils lisent (3k tokens au moins) |
| auto, désactivé | ses 5 derniers scripts ont économisé moins d'un dixième de ce qu'ils ont lu, ou 15 tours sans script |
| un outil gardé direct | appelé seul dans la moitié de ses tours au moins, 800 tokens par réponse au plus (3 tours), 10 au plus |
| un serveur personnalisé gardé direct | nommé dans `[mcp] direct_servers` (Blender, Roblox Studio : leurs outils exécutent déjà du code), ou ses scripts ont fait des appels uniques et petits (5 scripts) |

Le profil (`<data>/code-mode.json` : chaque tour de la session globale un lot) est montré par **Réglages > MCP > Code mode: what it learned** (la palette `code_mode` ; `code_mode_reset` l'oublie). Un basculement ne demande aucun redémarrage : le client est prévenu aussitôt (`notifications/tools/list_changed`) et le modèle par la réponse suivante ; un outil masqué répond quand même, `execute` une fois désactivé est refusé avec la raison. Seulement quand la session globale tourne en `bypassPermissions` : un script s'exécute avec vos droits, comme son shell. Les serveurs personnalisés passent aussi par des scripts (`[mcp] code_external`, leurs outils hors de sa liste, démarrés seulement quand un script les utilise) dès son prochain démarrage.

## L'outil docs {#docs}

L'outil `docs` permet à la session globale de chercher dans cette documentation ou d'ouvrir une page pour vous (`search`, `page`, `open`). Voir la [référence des outils MCP](page:mcp-tools).
