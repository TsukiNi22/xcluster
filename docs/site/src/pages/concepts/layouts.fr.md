+++
title = "Dispositions"
summary = "Liste, grille, onglets et hub : comment les sessions sont disposées dans chaque interface et comment passer de l'une à l'autre."
section = "concepts"
order = 140
keywords = "disposition layout liste grille onglets hub tableau arbre f2 panneaux grid_open navigation"
+++

`[ui] layout` (réglages, `F2`, `--layout`, la palette) choisit comment les sessions sont montrées : `list`, `grid`, `tabs` ou `hub`. Le terminal montre `list` ou `grid` ; `tabs` est pour la fenêtre et la page web.

## Liste {#list}

La liste des sessions à gauche avec la conversation active et ses **panneaux** à droite : tokens (dernier prompt, courant, total), contexte (utilisé / fenêtre ; avec Claude Code, comme son `/context` : la vraie fenêtre et le seuil d'auto-compact, une barre colorée par partie - prompt système, outils, MCP, fichiers mémoire, skills, messages - avec la place libre et celle gardée pour la compaction, chaque partie avec ses tokens ; demandé par une requête de contrôle à son démarrage, pendant un tour (toutes les 15 s au plus), après une compaction et après chaque tour, rien d'écrit dans la conversation, ce qui est venu depuis compté dans *Messages* (`~`) pour que les parties fassent toujours le total), le contexte et les tokens courants qui montent **en temps réel** pendant qu'un tour streame (le prompt, la sortie et les résultats des outils estimés à ~4 caractères par token, marqués `~`, remplacés par les vrais dès que l'API les donne), coût (session, le tour en cours estimé d'après ses tokens (`this turn ~$0.04`, réparti en direct en entrée, sortie, écriture et lecture du cache depuis la 3.5.0), dernier tour, budget, limites 5 h / 7 j avec le temps restant avant leur remise à zéro : `5h limit (4h40m)`, `7d limit (3d5h)`, `(40m12s)` sous une heure), usage (le fournisseur : aujourd'hui, 7 jours, total, les fenêtres du compte), skills, git (branche, graphe), diff, outils (chronologie), fichiers (modifiés). Les panneaux sont une préférence de vue d'un **type** de session (globale, sous-globale, sous-session, annexe) : activés depuis la palette sur une session, toutes les sessions de son type suivent, en direct dans chaque interface (l'élément épinglé replié aussi) ; `[ui] panels` les fixe pour un type jamais changé. La liste défile (`↑ n more / ↓ n more`) et garde l'entrée **Tasks** en haut.

**Tokens sur un abonnement** (3.6.0) : chaque nombre de tokens d'une session se lit `144k (52k / 3%)` - les tokens bruts, puis les tokens comme les limites les pèsent (lecture du cache ×0,1, écriture ×1,25 pour 5 min / ×2 pour 1 h, le reste ×1) et la part d'une fenêtre de 5 h qu'ils valent, mesurée d'après le % du compte et les transcripts de la fenêtre. Les endroits étroits (la liste de côté) gardent le % seul : `144k (3%)` ; une clé d'API montre le nombre brut seul. Le **rythme de consommation** (`[ui] burn_rate`, actif) donne le rythme des `burn_minutes` (30) dernières minutes : `5h ~2.1%/h, out ~16:40 (reset 17:00) · 7d ~0.3%/h` (*holds to its reset* quand la fenêtre se réinitialise avant ; `~$0.80/h, ~$19/day` sur une clé d'API) dans les panneaux Cost, `/usage` et l'en-tête de la page web, qui montre aussi le coût du tour en cours par partie (entrée, sortie, cache), en direct. Dans les panneaux, le rythme de consommation tient sur des lignes courtes par fenêtre (`burn 7d`, `out`, `reset` ; `holds` quand la remise à zéro arrive avant), une heure d'un autre jour donnée avec son jour ; une valeur trop longue pour sa ligne passe à la suivante.

**Réglages des tokens** (3.7.0) : `[ui] tokens_format` choisit `both` (par défaut), `raw` (`144k (3%)`) ou `weighted` (`~52k (3%)`) ; `[ui] tokens_window` prend le % de la fenêtre de 5 h (`5h`) ou de la semaine (`7d`). Le compte est en direct : le tour en cours s'ajoute pendant qu'il arrive (`~` estimé d'après son texte jusqu'au vrai nombre de l'API). Le survol d'un compte (liste de la fenêtre, en-tête web, page stats) donne les nombres exacts et les deux fenêtres : `104,000 tokens · weighted 14,000 · 2.0% of a 5 h window · 0.2% of the week`.

**Usage par compte** (3.10.0) : chaque tour est marqué du compte avec lequel Claude Code est connecté à ce moment (`~/.claude.json`) ; `/usage` et l'outil `usage` séparent chaque compte (aujourd'hui, 7 jours, total, l'actif en premier), disent comment cet ordinateur est connecté (abonnement, clé d'API, non connecté), et une fenêtre utilisée au-delà de sa limite comme `0% (over by 12%)` (`overage_percent` ; `used_percent` tenu à 100). Un changement de connexion est signalé une fois et ses fenêtres sont relues.

## Grille {#grid}

Chaque session est une cellule avec son état, son modèle et son dossier ; les cellules gardent une taille minimale (38 x 8) et les lignes qui ne tiennent pas défilent (`rows 1-3 of 5`). Sur un **prompt vide** les flèches passent d'une cellule à l'autre (haut / bas gardent la colonne, gauche / droite tournent dans la ligne) ; avec un prompt en cours d'écriture elles l'éditent et `Alt+flèches` déplacent toujours. `Shift+Entrée` ou `Alt+O` (`grid_open`) ouvre la session ciblée dans la disposition liste. `Ctrl+B` puis une flèche, et `Alt+PageUp` / `PageDown`, `Alt+Home` / `End` naviguent aussi.

## Onglets et hub {#tabs}

`tabs` (fenêtre, page web) met un onglet par session. Dans la page web les vues sont *Chat*, *Grid* (une carte par session avec un champ de message), *Board* (votre tableau de bord de tuiles déplacées par glisser-déposer, tailles S / M / L, gardé dans le navigateur), *Hub* (un graphe : voir [la taxonomie](page:taxonomy#graph)) et *Tree* (sessions par dossier de projet). Sur téléphone les vues sont une barre d'onglets.

## Navigation {#navigation}

`Ctrl+N` / `Alt+P` suivante / précédente, `Alt+1`..`Alt+9` session N, `Alt+flèches` et `Ctrl+B`-flèches par côté, `Alt+G` le graphe. La liste et la grille défilent pour garder la session visible. Voir [Touches](page:keys-reference).
