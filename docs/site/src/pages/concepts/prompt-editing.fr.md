+++
title = "Édition du prompt"
summary = "Échap pour reprendre ou revenir en arrière, la réserve, l'historique, les touches de l'éditeur de ligne, le mode vim, le texte collé et les modes du prompt."
section = "concepts"
order = 130
keywords = "prompt édition échap rewind reprendre réserve stash historique vim éditeur de ligne touches coller pastilles commande shell commandes vi file"
+++

## Échap : reprendre ou revenir en arrière {#esc}

Une seule règle, choisie selon ce qui se passe (`[keys] take_back`) :

- Un prompt **en file** revient dans l'éditeur, retiré de la file. Une session Claude Code prend les prompts en file dans le tour en cours, comme la file de Claude Code (`[sessions] queue_given`) : gardés et modifiables tant que l'agent ne fait qu'écrire, donnés dès qu'un de ses outils tourne, pris à son étape suivante - `auto` (par défaut) : tous ceux en attente d'un coup quand ils vont ensemble (de la même source, courts, de la place dans son contexte, pas de compaction en cours), sinon un par étape ; `one` : un par étape ; `step` : tous d'un coup - (affichés `↳ given`, plus repris, sortis de la file dès que son transcript dit qu'il les a pris : un quit ou une mise à jour qui arrête le tour ne renvoie que ceux qu'il n'avait pas pris, jamais un deux fois) ; `end` les garde jusqu'à la fin du tour.
- Seuls **vos** prompts en file reviennent en édition : celui mis en file par la session globale, une autre session, une tâche, une planification ou un formulaire reste à sa place (`↑` et `Échap` passent par-dessus jusqu'à votre précédent, sa ligne dit qui l'a envoyé). `F8` envoie le premier tout de suite, un clic sur une ligne envoie celui-là, les autres gardent leur ordre. `[sessions] queue_protect = false` (Réglages > Sessions) traite tous les prompts en file comme les vôtres.
- Un tour **en cours** (ou en attente d'une permission) : `Échap` `Échap` (le premier `Échap` le signale) l'interrompt et seul ce prompt est repris - jamais `↑`, qui ne reprend qu'un prompt en file : il quitte la conversation (claude repart du message précédent) et son texte revient dans l'éditeur pour être modifié et renvoyé (`prompt taken back`).
- **Rien en cours, prompt vide** : le **choix de retour en arrière** liste les prompts de la conversation, du plus récent, chacun avec son heure, sa première ligne et la taille de sa réponse ; `↑` / `↓` choisissent, Entrée revient juste avant (le prompt revient dans l'éditeur, les messages suivants quittent la conversation d'où l'agent reprend), la ligne `Cancel` ou Échap ne change rien. Une ligne montre ce qui sera abandonné. `/rewind` l'ouvre aussi. Jamais pendant qu'un tour tourne.
- **Rien en cours, un prompt en cours d'écriture** : `Échap` `Échap` le vide.

Ce qu'un retour a retiré est gardé dans `rewind/<session>-<heure>.json` du dossier de données (la transcription propre de claude n'est jamais touchée, donc l'ancienne conversation peut être reprise à son ancienne feuille) ; avec `[ui] stash_rewound = true` les prompts abandonnés vont aussi dans la réserve.

**Une commande de l'agent passe en premier.** `/compact`, `/init` ou toute commande de Claude Code ouvre son message, dans la session globale aussi. Les notes qu'xcluster ajoute à un prompt attendent le suivant. L'agent exécute la commande au lieu de la lire comme du texte.

**Un `/compact` coûteux demande d'abord** (3.5.0). Il relit tout le contexte hors cache : son coût (tokens, et le prix API quand il est connu) est dit à chaque fois ; au-delà de 2x un prompt normal maintenant, une fenêtre propose *Cancel* (en premier) ou *Compact now*.

## Commandes et skills du même nom {#same-name}

La complétion de `/` liste chaque commande et skill avec sa source (`local`, `built-in`, un plugin, un lien importé). Quand deux portent le même nom - le `/context` de xcluster et celui de l'agent, votre skill `export` et le `/export` de xcluster -, les deux sont listés, et celui choisi garde un identifiant caché après son nom : des caractères « tag » invisibles que le curseur et Retour arrière traitent comme un seul bloc avec la dernière lettre. Le cœur lance alors la commande de xcluster ou envoie la commande de l'agent / le skill à l'agent ; l'identifiant est retiré avant que quoi que ce soit n'atteigne l'agent ou le transcript. Un `/nom` tapé à la main reste la commande de xcluster. Plus loin dans le prompt, les commandes qui n'agissent qu'en premier mot sont grisées en bas (`start of prompt only`) et Entrée seule envoie le prompt.

Chaque entrée dit aussi ce que la choisir coûte, dans un second badge (sa légende sous la liste, dans l'infobulle de la fenêtre) :

| Badge | Ce qu'il veut dire | Entrées |
| ----- | ------------------ | ------- |
| `local · 0 tok` | xcluster seul : aucun token, la session pas réveillée | chaque commande de xcluster sauf les six ci-dessous |
| `agent · 0 tok` | le CLI de l'agent répond sans son modèle | les `/context`, `/cost`, `/status`, `/todos`, `/release-notes`, `/mcp`... de l'agent |
| `tokens` | un tour du modèle | les skills et plugins, `/compact`, `/init`, `/review` de l'agent et toute commande non listée ; `/continue`, `/retry`, `/now`, `/keepwarm`, `/schedule`, `/describe` de xcluster |

## La réserve {#stash}

`Ctrl+S` met le prompt de côté et vide l'éditeur, `Ctrl+P` reprend le dernier, `Ctrl+L` ouvre la **liste** : du plus récent, avec l'heure, la première ligne et la session où il a été écrit. Entrée en charge un dans la session au premier plan et le retire de la réserve (avec un prompt déjà écrit : *Replace* - celui en cours d'écriture part dans la réserve -, *Append* ou *Cancel*) ; `Suppr` / `x` en retire un (`u` annule) ; `X` vide tout en deux étapes. La réserve est globale (`stash.json` du dossier de données, conservée entre les redémarrages) : au plus `[ui] stash_max` (10) ; pleine, `Ctrl+S` refuse et rien n'est perdu (`stash_full = drop_oldest` fait de la place à la place). Limites : 256 Ko par prompt, 4 Mo au total.

## Historique {#history}

`↑` / `↓` se déplacent par **ligne visuelle** dans un prompt replié, en gardant la colonne ; sur la première ou dernière ligne l'**historique** de la session s'affiche, jamais en boucle ; ce que vous écriviez est gardé pendant la navigation. Chaque prompt s'affiche avec ses seules images et textes collés (ses pastilles) : ceux des prompts parcourus avant ne restent jamais, et de retour sur le prompt en cours seuls les siens sont là. `Ctrl+R` ouvre la liste de l'historique (tapez pour filtrer, `Tab` : toutes les sessions). Il garde les 1000 derniers prompts (`history_limit`) avec leurs images et textes collés.

## Touches de l'éditeur de ligne {#keys}

Le prompt et chaque fenêtre qui prend du texte (la réponse *Other*, le chat d'une question, les formulaires, les valeurs de réglages, les filtres, renommer, décrire, cd...) utilisent le même éditeur de ligne :

| Touches | Action |
|---|---|
| `←` `→`, `Ctrl+←` `Ctrl+→` / `Alt+b` `Alt+f` | un caractère (un emoji, un accent : une cellule), un mot |
| `Home` `End` / `Ctrl+A` `Ctrl+E`, `Ctrl+Home` `Ctrl+End` | la ligne, le texte |
| `Retour arrière` `Suppr`, `Ctrl+Retour arrière` / `Alt+Retour arrière` / `Ctrl+W`, `Ctrl+Suppr` / `Alt+d` | un caractère, le mot avant, le mot suivant |
| `Ctrl+U` / `Ctrl+K`, `Ctrl+Y` | jusqu'au début / la fin de la ligne (gardé), le remettre |
| `Ctrl+Z` / `Ctrl+Shift+Z` | annuler / rétablir |
| `Shift` (+ `Ctrl`) + flèches / `Home` / `End` | sélectionner ; taper remplace la sélection |
| `Ctrl+Shift+C` / `Ctrl+X` / `Ctrl+Shift+V` (`Ctrl+V`) | copier / couper / coller (collage bracketed aussi) |
| souris | un clic place le curseur, glisser sélectionne, double clic prend un mot |

Les mots et le kill ring fonctionnent dans le prompt là où aucune action de `[keys]` n'utilise la touche ; un mot de passe se tape à l'aveugle. `Ctrl+E` édite tout le prompt dans votre éditeur (`[ui] editor`, sinon nvim, vim, vi, `$VISUAL`, `$EDITOR`, emacs -nw, nano). **Other** et le chat d'une question sont ce même éditeur, directement dans leur fenêtre : tout ce qui précède (images, blocs, complétion, couleurs, `Ctrl+E`).

## Mode vim {#vim}

`/vim`, la palette ou `[ui] vim = true` : le prompt démarre en Insert, `Échap` passe en Normal (`h j k l`, `w b e`, `0 ^ $`, `gg G`, `f t F T`, `x X s S D C`, `dd cc yy`, opérateurs avec mouvements, `p P`, `u` / `Ctrl+R`, compteurs, `v` / `V` visuel). En Normal, Entrée envoie.

## Texte collé et pastilles {#paste}

Un collage de plus de `[ui] paste_lines` (3) lignes ou `paste_chars` (800) caractères est un bloc `[Pasted text #N +L lines]`, envoyé, mis en réserve et édité (`Ctrl+E`) comme son texte complet. Les images collées du presse-papiers sont `[Image #N]`, enregistrées par contenu donc la même image est une seule référence. Une pastille par image ou texte collé se tient au-dessus du prompt : le survol le montre, un clic le remet, un clic droit ouvre une image dans la visionneuse du bureau. `Retour arrière` sur un bloc le retire en entier. Chaque collage (un bloc ou un texte court) est **signalé à l'agent** : il le reçoit entre `<pasted>` et `</pasted>`, tandis que vous voyez le texte simple dans le prompt, le transcript et l'historique (deux marques invisibles). Une commande collée au début d'un prompt vide (`!`, `/`, `:`) garde son mode.

**Un prompt envoyé garde ses parties spéciales un peu à part** dans le transcript (terminal, fenêtre, page web) : ses `/skills` et `/commandes` qui existent, ses `@fichiers`, `::sessions`, `#labels` et `$catégories` (une catégorie ou un tag des sessions), `[Image ...]` et `[Pasted text ...]` dans une nuance de sa couleur et soulignés (en pointillés sur la page), ce qui a été collé dans une nuance de sa couleur seulement, son `` `code` `` à part comme du code. Le prompt en cours de frappe et les champs des fenêtres de questions montrent les mêmes couleurs, et `#` complète les tags des sessions, `$` leurs catégories. La session garde la place des collages avec l'entrée (son journal) : elle reste après un redémarrage.

**Un `::nom` ou `::id` de session est un lien** dans les prompts et réponses du transcript (terminal avec la souris active, fenêtre, page web, application Android) quand il désigne une session, ouverte ou fermée ; un nom inconnu reste du texte. Le survoler (un appui long au toucher) montre sa fiche d'après ce que le cœur sait déjà, sans appel au modèle : nom, id, état, catégorie et tags, résumé, dernière activité, dossier, modèle, tours. Un clic affiche cette session ; une session fermée est restaurée après confirmation (terminal : un second clic dans les 5 s).

**Groupes.** `::sub-session`, `::sub-global`, `::root`, `::global`, `::here` et `::annex` désignent les sessions de ce type vues depuis celle où vous écrivez ; `::-groupe` veut dire les autres, `:::groupe` toutes celles du cluster. La complétion montre combien de sessions chaque groupe contient. Un `s4` nu ou un ancien nom dans une réponse s'affiche `::nom (s4)`, un lien qui suit les renommages.

**Un prompt envoyé reste tel qu'il a été écrit** : ses images sont `[Image #N]` (pas leur chemin) et un collage plus long que `paste_lines` / `paste_chars` est son `[Pasted text #N +L lines]` (un plus court reste dans le texte), dans chaque interface. La souris sur l'un l'affiche - l'image (terminal : dans un coin de la transcription ; fenêtre : une infobulle ; page web : une vignette), les premières lignes du texte - et un clic l'ouvre : l'image dans `[ui] image_viewer` (sinon le programme du bureau ; un nouvel onglet sur la page), le texte entier dans un popup (`Copy` dans la fenêtre et sur la page). L'agent reçoit toujours les images et les textes entiers.

**`[I` / `[T` tapés à la main** (terminal, fenêtre) proposent les images - celles des prompts envoyés et les plus récentes de votre dossier Images et de ses dossiers de captures d'écran - et les textes collés dans les prompts envoyés, les plus récents d'abord : celui choisi (`Entrée`, `Tab`, un clic) devient son bloc `[Image #N]` / `[Pasted text #N]`. Rien de choisi : ce que vous avez tapé reste du texte, même un `[Image #1]` entier.

**Un gros collage prend du temps : son popup dit où il en est.** Un terminal donne un collage caractère par caractère, et `Ctrl+V` lit le presse-papiers en arrière-plan : passé 0,4 s le popup *Importing...* montre sa taille jusque-là et ses étapes, et l'écran continue. Un texte de plus de 64 Mo est coupé, et c'est signalé. Un collage n'est **jamais des touches** : avec un popup à touches ouvert (un appareil qui demande à se connecter, la carte de cet ordinateur...) il est refusé avec une note, jamais pris pour sa réponse ; les lettres d'un collage ne sont jamais les touches d'un popup au-dessus de l'écran.

**`Ctrl+V` colle ce que tient le presse-papiers**, et dit pourquoi quand il ne le peut pas : une image est un bloc `[Image #N]` ; les fichiers copiés dans un gestionnaire de fichiers sont joints (une image en bloc, un autre fichier en `@chemin` ; le chemin d'un dossier est collé) ; un texte est collé. Un presse-papiers vide, un type qui n'est rien de cela, `wl-paste` absent (ou `xclip` sous X11) ou une lecture ratée donnent une ligne qui le dit, et rien n'est mis dans le champ. Dans un champ d'une question, ce qui est joint est rangé avec la session qui demande et envoyé par son chemin ; le chat d'une question ne prend que du texte.

**Prompt non envoyé** : ce que vous avez tapé sans l'envoyer est gardé (un instant après chaque modification et à la fermeture) et revient au lancement suivant, même après un plantage ; envoyer ou vider le prompt l'efface. Le terminal et la fenêtre l'enregistrent dans `drafts.json`, la page web et l'appli dans leur navigateur. La réserve est enregistrée aussi (`stash.json`) et liée à sa session comme l'historique : les prompts de la session en premier dans sa liste, le plus récent de la session repris d'abord. Un prompt plus haut que sa zone garde une ligne visible au-dessus et au-dessous du curseur.

## Le chat d'aide : `?` {#helper}

Une ligne qui commence par `?` **n'est pas envoyée à la session** : elle ouvre l'aide, un chat à part à côté des sessions, et `?pourquoi s4 attend` pose la question aussitôt. `?` seul, `Alt+C` (`[keys] helper`), `Ctrl+K` *Helper chat* et `/helper [question]` l'ouvrent aussi, dans le terminal, la fenêtre et la page web. Tape `\?` pour envoyer à la session un prompt qui commence par `?`.

Elle t'aide sur ta question ou ton idée, avec un œil critique : elle discute tes choix et n'approuve pas pour approuver. Elle **ne fait que lire** : l'état des sessions, leurs transcripts, la recherche, les réglages, les tâches, les programmations, la consommation, les skills, la documentation et les fichiers ; elle ne peut ni envoyer, ni créer, ni fermer, ni changer un réglage, ni rien lancer, et le cœur refuse ces commandes venant d'elle. Aucune session ne voit ce chat. Son `Read` est refusé sur `credentials.json` ; avec un autre fournisseur que Claude elle n'a que le résumé des sessions, aucun outil.

`Esc` ferme le panneau (une réponse en route continue), la conversation est gardée, même après un redémarrage, la même pour toutes les interfaces, jusqu'à `/clear`. Ses commandes `/` sont les siennes : `/clear`, `/model` (affiché, ou réglé pour ce chat : `/model sonnet`), `/help`. Le modèle est `[helper] model` ; vide : celui du chat à propos d'une question (`[sessions] chat_model`, sinon un petit). Chaque réponse montre ses tokens et son coût ; une question est un processus à part, elle coûte donc comme un tour court.

## Améliorer le prompt {#improve}

Avant l'envoi, `Alt+I` (`[keys] improve`), `/improve`, `Ctrl+K` *Improve the prompt* ou le bouton **✨** à côté du champ (fenêtre, page web, téléphone) fait réécrire votre texte par le modèle d'aide : même sens, fautes corrigées, le but, les détails et le résultat attendu explicités ; il n'invente aucune exigence. Il lit le prompt et la fin de la conversation, rien d'autre. **Il n'envoie jamais rien** : l'envoi reste votre propre touche.

Le panneau montre le vôtre et la réécriture côte à côte : **l'utiliser** (`Entrée` ; `Ctrl+Z` rend le vôtre), **l'utiliser et l'améliorer encore** (`M`), **recommencer** (`R`), **en anglais** (`T`, désactivé par défaut ; `/improve en [texte]` le demande d'emblée) ou **garder le vôtre** (`Échap`). `/improve revert` rend votre original, même après l'avoir accepté ; `/improve show` rouvre le dernier résultat. Un vrai doute peut d'abord venir en question ; la réécriture suit vos réponses.

Gardés exactement tels quels, jamais donnés au modèle : blocs de code et code en ligne, `@fichiers`, chemins et liens, `::sessions`, `#étiquettes`, `$mots`, images et blocs collés, un `/commande` ou `?` en tête. Une réécriture qui en perd ou en change un ne remplace rien. Une ligne `!` ou `:`, un champ vide ou plus de 40 000 caractères ne sont jamais réécrits. Le modèle est celui du chat d'aide (`[helper] model`) ; son coût est affiché dans le panneau.

## Modes du prompt {#modes}

Un premier caractère change ce que fait le prompt : `!<commande>` lance votre shell dans le dossier de la session (la sortie va dans la conversation et est donnée à l'agent avec votre prompt suivant si vous êtes d'accord : *this time / always / not this time / never* ; une commande de plus de 8 s passe en arrière-plan comme un shell `b1`, listé par `/shells` avec les agents et shells de la session, `/jobs` listant ce qui tourne dans toutes les sessions ; `F7` / `Alt+B` ouvre le travail d'arrière-plan de la session par genre - agents, shells, moniteurs et réveils, jobs lourds : `↑` `↓` choisissent, `Entrée` ou un clic le détail, `s` en arrête un après confirmation, `Échap` revient) ; `:s/old/new/` réécrit votre dernier prompt ; `:r <fichier>` / `:r !<commande>` lit un fichier ou une sortie dans le prompt ; `:w`, `:e`, `:q`, `:qa` ; `:set clé=valeur` ; `:g/texte/` cherche. `@` complète les fichiers, `/` commandes et skills, `::` les sessions. Depuis la page web et l'application `!` est refusé sauf `[web] shell = true`.

Un premier `/` affiche le mode commande tant qu'une commande lue seulement au début correspond encore (les commandes locales de xcluster, les commandes intégrées de l'agent) : le signe `/`, le nom de la commande en couleur, ses arguments estompés à la suite et, avant la cible, l'étiquette de la liste de complétion - `command · local · 0 tok` (vert), `agent · 0 tok` (accent) ou `tokens` (jaune), et simplement `command` tant que le nom s'écrit. Un chemin, un mot inconnu ou un skill redonne aussitôt le prompt normal. Le texte envoyé est inchangé.
