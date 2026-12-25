+++
title = "Réglages"
summary = "La page de réglages, config.toml, valeurs dangereuses, réglages protégés, l'onglet Services et la recherche d'un réglage."
section = "guide"
order = 60
keywords = "overview notes changement réglages redémarrer retard profiles profils sync shared partagés réglages config.toml f9 dangereux protégés services service systemd recherche profils fournisseurs styles contexte fenêtre compactage maintien au chaud réveil keep warm"
+++

## La page de réglages {#page}

`F9` (ou la palette, *Settings* ; le ⚙ de la page web) ouvre une page façon BIOS : un onglet par section (Interface, Agent, Commands, Global session, Sessions, Voice, Keys, Web, Attachments, Notifications, Orchestrator, Services...), l'aide de l'option choisie à droite.

- Terminal : `↑↓` choisir, `←→` ou `Entrée` changer un choix, basculer ou modifier un nombre, `Entrée` édite un texte, `Tab` / `Shift+Tab` changent de section, `Ctrl+S` sauvegarde (la page reste), `F10` sauvegarde et quitte, `Échap` quitte (changements non sauvegardés : *Save the changes?*). `*` marque les modifiés. Une fenêtre ouverte depuis la page (une ligne en entier, le mode code, la clé d'un fournisseur) s'affiche par-dessus, et `Échap` revient au même onglet et à la même ligne.
- Les changements sont écrits dans `config.toml` (seulement les valeurs, ses commentaires conservés) et rechargés à chaud. Les options marquées *applied at the next start* demandent un redémarrage. Chaque option est listée dans la [référence des réglages](page:settings-reference), et son défaut dans la [référence de configuration](page:config-reference).
- Les profils (`[profiles.<nom>]`), fournisseurs propres (`[providers.<nom>]`) et styles propres (`[styles.<nom>]`) restent dans le fichier.

## Chercher un réglage {#search}

`/` ou `Ctrl+F` dans la page, ou `setting:` dans la palette. La recherche tolère les fautes, porte sur le nom bien avant la description, et dit où elle a trouvé. Les pages *Overview* et *Debug* en sont exclues : leurs lignes reprennent les réglages des autres pages, ou ne sont pas des réglages. La recherche de la documentation, en haut de chaque page, couvre les mêmes réglages, outils et touches.

## Valeurs dangereuses {#danger}

Un **⚠** jaune marque chaque réglage qui peut être dangereux et son nom devient **rouge** tant que sa valeur est la dangereuse : `bypassPermissions` pour les nouvelles sessions ou la session globale, `allow_bypass`, `bypass_to_global`, des `extra_args` qui sautent les permissions, l'accès web sans approbation, ouvert à Internet (`remote = router`), son shell, http simple, un serveur MCP ajouté. En changer un ne demande rien ; la sauvegarde les liste avec leurs avertissements dans une seule fenêtre. `:set` exige `:set!` pour eux et le socket de contrôle / le MCP refusent sans `confirmed`.

## Réglages protégés {#protected}

La session globale peut changer la plupart des réglages (`settings_set`) mais jamais les **protégés** : le web ouvert plus largement, les permissions des agents, les programmes lancés comme vous (`commands.*`, éditeurs, visionneuses), les limites et la politique de modèles, les [sous-globaux](page:sub-global#setting) (`[global] leads`, `max_leads`), les sources de plugins, les serveurs MCP et [qui les reçoit](page:callbacks-mcp#shared) (`[mcp] shared`), la [génération d'images](page:images) (`[images]`). Elle vous demande, et vous les changez ici. La liste est dans [Sécurité](page:security#global).

## Ce dont un réglage a besoin {#needs}

Ce qui manque à un réglage est dit en rouge à sa droite (`✗ ...`) : un programme introuvable (éditeur, visionneuse, agent), `upnpc` pour `remote = router`, `tailscale` non connecté. Quand un paquet l'installe, `[i]` / *Install...* le fait (le terminal demande `sudo`, la fenêtre et la page web utilisent la fenêtre de mot de passe du bureau).

## L'onglet Services {#service}

Une carte par sous-service, avec son état et ses boutons :

- **Service (systemd)** : la phrase de réveil pendant que xcluster est fermé (`xcluster service setup | enable | disable | start | stop | restart | status | logs | remove`). L'unité `~/.config/systemd/user/xcluster.service` démarre avec la session graphique ; ce qu'elle ouvre est *Interface > Front-end* (une fenêtre, sinon un terminal).
- **Web access** : état, adresse, code, si l'extérieur est joint ; ouvrir / fermer, nouveau code.
- **Core** : pid, version et build, qui l'a lancé, ses interfaces par genre, sessions au travail, combien de temps il restera en arrière-plan ; redémarrer, tout arrêter.
- **Voice**, **MCP servers**, **Outside (router / tailscale)**.
- **Keep after logout** / **Stop at logout** (3.5.0) : `loginctl enable-linger` (le mot de passe demandé dans une fenêtre), pour que le cœur continue après la déconnexion.

## Profils {#profiles}

Chaque xcluster de l'ordinateur partage `config.toml` et le relit quand il change : un réglage changé quelque part l'est partout. **Réglages > Profiles** garde des copies nommées de tous les réglages : *Save the settings of now as…* (n'importe quel nom), puis sur chaque profil **Apply** (les réglages d'avant gardés : *Undo the last apply*), **Save the settings of now into it**, **Rename…**, **Note…**, **Archive** / **Unarchive**, **Delete** (la corbeille 7 jours : *Restore* ou *Delete for good*, puis supprimé). Les mêmes cartes dans le terminal, la fenêtre, la page et l'app.

## Comptes et limites {#accounts}

*Accounts & limits* liste chaque fournisseur avec son état (clé stockée, connexion faite, ou ce qui manque). `xcluster auth login <fournisseur>` demande une clé sans écho et la stocke dans le trousseau (`secret-tool`) ou `credentials.json` (`0600`), jamais dans `config.toml`. Les **limites** plafonnent ce que les sessions peuvent dépenser ensemble par jour, semaine et mois (`[limits]`), comptées pour les clés d'API seulement (`scope = keys`) ou tout, avec *Block at the limit* et *Warn at* une part.

## Plugins et skills {#plugins}

La page **Plugins** (`/plugins`, la palette *Plugins*, dans chaque interface) liste d'abord les **sources** - un dépôt, un dossier, un `.zip` - chacune avec ce qu'elle propose, a installé et a activé, sa dernière synchronisation et son dernier commit (ou sa date). Une source ouverte montre son offre en **liste à cocher** : cochez-en plusieurs (ou toutes), puis installez, retirez, activez ou désactivez les cochées d'un coup. Chaque source peut être synchronisée tout de suite, installée ou retirée en entier, désactivée (tout ce qu'elle a désactivé, gardé installé) puis réactivée, voir sa **synchro auto** coupée (tirée à la main seulement), ou être retirée. *Sync all* tire toutes les sources ; `[plugins] sync_hours` (24) fixe la fréquence des sources en auto. La page de réglages ne garde que les sources et cette fréquence. Le code d'une source s'exécute en votre nom : n'ajoutez que des sources de confiance.

**Les skills des sessions.** Chaque session liste, lit, vérifie (le format Agent Skills), audite et crée des skills avec des outils MCP de xcluster (`skill_list`, `skill_read`, `skill_check`, `skill_audit`, `skill_create`) ; modifier un fichier (`skill_write`), en installer un depuis un dossier, un `.zip` ou un dépôt (`skill_install`) ou en retirer un (`skill_remove`, vers la corbeille de xcluster) vous est demandé d'abord - Autoriser / Refuser à côté du diff ou de l'audit. L'audit lit chaque ligne du skill (un script téléchargé puis lancé, une arborescence supprimée, root, des clés envoyées dehors, un `SKILL.md` qui dit à l'agent de cacher quelque chose...), ses permissions et son intégrité (modifié hors de xcluster) et dit `danger`, `review` ou `clean`. Ils vivent dans `[plugins] skills_dir` (`<data>/skills`) et sont liés pour les agents de `[plugins] skill_links` (Claude Code et Codex par défaut ; opencode, Qwen, Gemini, `~/.agents/skills` ou un dossier) : *Réglages > Plugins* montre ces deux réglages et une ligne par skill avec sa vérification et son audit.

## Contexte et maintien au chaud {#context}

- **Compaction, par type de session** (sa propre page des réglages) : le contexte qu'une session garde au plus ; au-delà, la conversation est compactée (Claude Code `CLAUDE_CODE_AUTO_COMPACT_WINDOW`). Plus petit : chaque étape coûte moins mais la session oublie plus tôt ; plus grand : l'inverse. Chaque choix montre le contexte moyen et les compactions des 7 derniers jours de son type.

| Type | Réglage | Défaut |
|---|---|---|
| Session globale racine | `[global] context` | `auto` |
| Autres globales | `[compaction] global` | same as sub-session |
| Sub-globales | `[compaction] sub_global` | same as sub-session |
| Sous-sessions | `[sessions] context` | `auto` |
| Sessions one-shot | `[compaction] one_shot` | same as sub-session |
| Sessions annexes (scratch) | `[compaction] annex` | same as sub-session |

  Une taille vaut `auto` (la fenêtre du modèle) ou toute valeur de `100k` à `1M` (`180k`, `500000`) ; une taille au-delà de la fenêtre du modèle est ramenée à la fenêtre, dit une fois. Au-dessus du type, trois listes `nom=taille` : `by_label` (catégorie ou tag), `by_project` (nom de dossier, ou chemin et ce qu'il contient), `by_model` (provider, modèle ou famille : `opus=400k` ; le modèle choisi pour la session, pas celui par défaut de l’agent) ; la première entrée qui correspond gagne.

  La règle la plus précise gagne : **fixée sur la session** (`session_spawn` `context`, `/context 200k`, Ctrl+K, MCP `session_set_context`) > catégorie / tag > projet > modèle > type > défaut. La taille est montrée avec sa raison (`200k, from: sub-session`) dans le panneau contexte, `/context` et les infos de session. `/context default` revient aux réglages.

  Toute taille de la plage peut être saisie : les champs des réglages, ou *Custom...* dans la liste `Ctrl+K` (min et max affichés ; une valeur fausse est signalée avec eux et gardée pour correction, rien n'est enregistré). `/autocompact <taille>` fait comme `/context <taille>` tant que xcluster fixe la taille (Claude Code refuse alors sa propre commande) ; seule, elle ouvre la liste, dans le terminal, la fenêtre et la page web. À `auto`, elle reste la commande de Claude Code.

  Un changement atteint les sessions ouvertes sans nouvelle conversation : dès qu'une session est au repos et qu'aucune de ses tâches de fond ne tourne, son agent repart sur la même conversation (cache de prompt gardé). Un réglage ne compacte jamais une session de lui-même : celle qui tient plus que la nouvelle taille **attend**, et la prend quand elle tient moins (`/clear`, compaction) ou quand on le demande là (`/context <taille>`, `/autocompact <taille>`, `/update session`), compactée alors. Une session promue ou rétrogradée prend la taille de son nouveau type. Sessions Claude Code seulement.
- **Workflows du modèle** (`[agent] workflow`, désactivé par défaut, sous le mode d'orchestration) : les workflows multi-agents du modèle lui-même, quand il en a (Claude Code : son outil `Workflow`, ultracode ; des dizaines d'agents, beaucoup de tokens). Désactivé : jamais, l'outil lui est retiré. Activé : permis et demandés, il les utilise sur une grosse tâche. Pour les sessions démarrées à partir de là.
- **Maintien au chaud** (`[sessions] keep_warm` : `off`, `chosen`, `all`, `background`) : une session inactive réveillée un peu avant que son cache expire (`keep_warm_margin`), compté depuis la **dernière requête** de son agent, donc une session reprise en arrière (Échap) reste au chaud. Un réveil ne s'empile jamais : quand le dernier prompt est encore un réveil, il est d'abord repris et le même prompt renvoyé sur le même préfixe en cache (un seul dans la conversation au plus). Un réveil est silencieux : ni notification (bureau, page, app), ni son, ni visage, ni notice. Son arrière-plan en cours (shells / agents) ne change rien : une session au repos qui attend une longue compilation est réveillée comme les autres (le mode `background` ne garde au chaud que celles-là). Les sessions marquées (`/keepwarm`) le restent après un redémarrage ou une mise à jour, et les réveils continuent pendant qu'une mise à jour attend (jobs, agent qui ne peut pas être transmis). Le cache compte depuis la dernière requête à laquelle l'agent a répondu : un réveil échoué est retenté jusqu'à l'expiration réelle, et un réveil refusé, un cache expiré ou l'arrêt de `keep_warm_hours` sont dits dans une notice (sujet de debug `keepwarm`). Un réveil ne reprend jamais le précédent tant que l'arrière-plan de la session tourne : cela relancerait son agent et arrêterait cet arrière-plan. Un réveil reste dans la conversation (son cache intact) mais s'affiche en une ligne grisée *♨ kept warm* : sa réponse cachée, jamais lue comme la réponse de la session. Refroidie (le PC en veille, le cœur arrêté, un réveil raté) : gardée au chaud de nouveau d'elle-même dès son tour suivant, jamais de `/keepwarm` à la main. Gardée au chaud `keep_warm_hours` après le dernier vrai tour (un prompt, une tâche ou un moniteur qui l'a réveillée, une reprise, `/keepwarm` ; 0 : jamais d'arrêt) : passé ce délai, la session n'est plus gardée au chaud et son ♨ disparaît, signalé une fois par une notice ; son tour suivant la réchauffe d'elle-même.
- **Maintien au chaud : durée du cache** (`[sessions] keep_warm_ttl`, affiché une fois le maintien actif) : le cache que suivent les réveils. `5` (par défaut) : environ 14 réveils par heure, sûr avec tout cache. `60` : un par heure, demande le cache d'1 h (un abonnement) ; en dépassement d'usage le cache repasse à 5 min, le réveil arrive alors trop tard et coûte un rechargement à froid. `auto` : le cache que les tours de chaque session écrivent vraiment (leur usage : jetons `ephemeral_5m` / `ephemeral_1h`), 5 tant qu'il n'est pas vu. Un ancien nombre est lu comme le plus proche de 5 / 60.

## Chat d'aide {#helper}

`[helper] model` est le modèle du [chat d'aide](page:prompt-editing#helper) (un prompt qui commence par `?`) : vide, celui du chat à propos d'une question (`[sessions] chat_model`), sinon un petit (haiku pour Anthropic, sinon le modèle de la session regardée) ; `/model` dans ce chat en règle un autre pour lui. `[keys] helper` (`Alt+C`) l'ouvre. Le même modèle réécrit un prompt à [améliorer](page:prompt-editing#improve) (`[keys] improve`, `Alt+I`).

## Overview et les changements dits aux sessions {#overview}

Un réglage qui change ce que fait un agent (politique de modèle, orchestration, méthode de travail, questions, droits des sous-sessions, serveurs MCP, prompts système et leurs fichiers...) changé n'importe où - cette page, `config.toml`, la session globale - est **dit à chaque session qu'il concerne** : une note cachée avec son prochain prompt, ou à l'étape suivante d'un tour en cours, avec la partie de son prompt système régénérée. La session globale n'est jamais prévenue de son propre changement.

- **Tell the sessions of a change** (`[agent] change_notes`) : `hidden` (défaut), `line` (une ligne grise *⚙ told: ...* dans le fil) ou `full` (la note elle-même).
- **Global session: dispatch reminder** (`[agent] delegate_reminder`) : `both` (défaut), `prompt`, `work` ou `off` - voir [la session globale](page:global-session#dispatch).
- Un changement est appliqué dès qu'il ne coûte rien. Ce qui coûterait des tokens maintenant **attend** (la session est *en retard*) : de nouveaux outils tant que son cache de prompt est chaud, une taille de compaction sous ce qu'elle tient. Il est pris de lui-même une fois gratuit (cache expiré, `/clear`, compaction). Settings > Overview montre *applied to N, waiting in M (~X tokens now)*.
- Appliquer maintenant : **Restart the sessions behind** (Overview), `/update session` (celle-ci), `/update sessions` (toutes les concernées), les deux mêmes dans `Ctrl+K`, MCP `session_update`. Au-delà de `[sessions] update_ask_tokens` (100000), `/update sessions` annonce d'abord le coût : la relancer dans les 2 min pour appliquer. `/update` seul installe toujours le xcluster plus récent.
- Un prompt système reste celui du début de la conversation jusqu'à sa prochaine compaction (Claude Code le garde à la reprise) : le changement est dit par la note en attendant.
- La page **Overview** (à la fin avec *Debug*, leurs onglets sur une ligne à part) regroupe ces réglages par thème avec leur valeur et leur défaut quand il diffère (`✱`) : Entrée ou un clic ouvre le réglage sur sa page. En dessous, l'état de chaque session (à jour, une note en attente, en retard) et les dernières notes données, en entier.
- **En un coup d'œil** (3.8.0) : la page s'ouvre sur des tuiles - les réglages rassemblés, combien diffèrent de leur défaut, les sessions en retard, celles avec une note en attente, les notes données (couleur d'alerte quand ce n'est pas zéro). Chaque thème est une carte ; chaque session montre son état en badge. La page *Code mode* s'ouvre de même (appels, scripts, tokens et coût économisés, échecs) et *Debug* montre ses démonstrations en grille de boutons.

## Économies automatiques {#savings}

Chacune activée par défaut ; elles baissent les tokens qu'une session relit sans changer ce qu'elle fait.

- **Conseil sur l'attente** (`[agent] poll_hint`) : un `sleep` de plus de 20 s ou une boucle `while` / `until` qui attend dans une commande reçoit une ligne de conseil (`run_in_background`, un Monitor), une fois par 10 minutes et par session.
- **Hook rtk** (`[agent] rtk_hook`) : rtk installé et pas déjà branché par vous, les commandes d'une session passent par `rtk hook claude` (sorties compactes) ; pas en mode `auto`, dont le classifieur refuse une commande réécrite.
- **Sous-sessions allégées** (`[agent] lean_profile`, `lean_deny`) : une sous-session n'a pas `ListAgents`, `SendFeedback`, `Artifact`, `ScheduleWakeup`, et voit les skills des autres sortes de projets (Roblox, média, C++, Python) par leur nom seulement.
- **Connecteurs des sous-sessions** (`[agent] sub_connectors`, désactivé) : une sous-session n'a aucun connecteur claude.ai sauf ceux donnés (`session_spawn connectors`, `session_connectors`).
- **Rappels de liste et du code mode** (`[agent] list_reminder`, `code_nudge`) : 15 appels d'outils sans liste de tâches, une liste inchangée depuis 10 appels, ou le 3e appel des outils d'xcluster un par un : une ligne cachée à l'étape suivante, une fois par tour. Les listes montrent le `fait/total` d'une liste, en couleur d'alerte quand elle est en retard.
- **Contexte d'une sous-session** (`[agent] task_tools`, `sub_bash_max`, `sub_short_skills`) : voir [les sous-sessions](page:sub-sessions#lean).
- **Alias** (*Réglages > Aliases*) : chaque alias de votre shell avec sa valeur, sa catégorie (dangereux, remplace une commande, raccourci) et ce que les agents en font : gardé, contourné (`command <nom>`), refusé ou non décidé. `[agent] alias_rights` dit qui décide d'un non décidé : les sessions (`undecided`), elles proposent et vous décidez (`ask`), vous seul (`off`).
- **Réponses relayées** (`[agent] report_rule`, `relay_batch`, `replies_wait`) : voir [la session globale](page:global-session#relay).
- **Compacter pendant l'attente** (`[agent] compact_wait`, désactivé) : une session qui attend son arrière-plan avec un contexte plus qu'à moitié plein est compactée, son réveil relit moins.
- **Commandes lourdes en file** (`[orchestrator] heavy_shims`) : voir [l'orchestrateur](page:orchestrator#shims).

## Code mode {#code-mode}

La page **Code mode** (avec *Overview* et *Debug*) regroupe ce que font les modes code avec les serveurs MCP - voir [le mode code](page:callbacks-mcp#code-routes) :

- **Stats**, sur une **période** (`[mcp] code_stats_period` : `1d`, `7d` par défaut, `30d`, `all`) : le mode code de xcluster (ses scripts, ce qu'ils ont économisé, les tours lourds, chaque outil ; Entrée : le profil entier) et le **skill code-mode** (`~/.claude/skills/code-mode`, toutes les sessions Claude Code de cet ordinateur) : appels par script, seuls, directs, les tokens économisés, puis **par serveur** et **par profil**.
- Les réglages du **skill**, écrits dans son propre `config.json` : la **priorité** (`tokens` / `cost`), le **bac à sable**, le **rappel après** N appels directs et la **compression au-delà** de N tokens de ses hooks (`0` : le préréglage de la priorité).
- La **route** des serveurs personnalisés : une pour tous (`[mcp] code_default`) et une par serveur (`[mcp_sources]`) : `auto`, `internal`, `external`, `direct`. Le `mode:` d'un profil l'emporte, puis la route du serveur, puis la globale.
- Les **profils** (notes par type de serveur) : leur en-tête, leurs stats, le texte entier sur Entrée. Une session en écrit un avec son outil `code_profile_write`.

## Outils et skills {#tools}

La page **Outils** (avec *Code mode*, *Overview* et *Debug*) liste chaque outil MCP et chaque skill donnés aux sessions claude (vus à leur démarrage, gardés dans `<data>/tools-catalog.json`) : une ligne par serveur, puis ses outils, puis les skills, chacun avec ses appels sur la période, une étiquette (`new`, `useless`, `rare`, `normal`, `often`) et son état actuel.

- Un **état** par ligne, gardé dans `~/.config/xcluster/tools.json` : `on` (donné), `off` (refusé à toutes les sessions), `manual` (caché au modèle, donné pour un tour quand le prompt le nomme : un outil par son nom, un connecteur par son nom, un skill par `/nom`), `auto` (le mode décide). L'état d'un serveur couvre ses outils ; un serveur de plus de 40 outils ne liste que ceux utilisés, nommés ou réglés.
- Appliqué **à chaud** : chaque agent claude en cours reçoit le changement en 5 s (`apply_flag_settings` : `permissions.deny`, `skillOverrides`), sans redémarrage ; une nouvelle session démarre avec.
- **Mode** (`[tools] mode`) : `manual` (défaut : seulement ce que vous réglez) ou `auto` : dès que les stats couvrent `min_history_days`, une ligne laissée sur auto avec moins de `hide_below` appels sur `period_days` et jamais nommée passe `manual`, revient `on` dès qu'un prompt la nomme. Jamais les outils nommés par les prompts système de xcluster, ni `ask`. Étiquettes : `rare_below`, `often_from`.
- **Rotation** (3.5.0) : une ligne cachée par auto revient à l'essai après `back_unused_days` (7, inutilisée) ou `back_rare_days` (14, rare) ; après `period_days`, elle est rejugée sur ses seuls appels d'essai (gardé dans `<data>/tools-rotation.json`).

### Skills en double {#duplicates}

Un skill installé deux fois (un personnel dans `~/.claude/skills` et le même nom dans un plugin, ou dans deux plugins) est listé deux fois à chaque agent. La page **Outils** marque ces lignes `duplicate (identical)` ou `duplicate (different)` (même `SKILL.md` ou non, liens suivis) ; la recherche des réglages les trouve avec `duplicate`.

- **Duplicate · &lt;skill&gt;** : chaque copie avec sa provenance, ses utilisations et les tokens de sa ligne ; choisissez la copie à garder, ou `both` (les deux). Copies identiques : la personnelle est recommandée et choisie. Copies différentes : `both` tant que vous n'avez pas choisi.
- **Duplicate copies** : `on` (par défaut) liste tout ; `off` coupe les copies non gardées. Son texte montre avant ce qui part, les tokens économisés dans chaque session et ce qui reste. Rien n'est supprimé ; `on` remet tout. Réglage réservé à vous (pas à un agent).
- Une copie personnelle est coupée tout de suite. Claude Code ne peut pas masquer **un** skill d'un plugin (`skillOverrides` ignore les skills de plugin) : un plugin entier est coupé pour les agents de xcluster (`enabledPlugins`, vos propres réglages intacts), à leur prochain démarrage (*Overview > Restart*), seulement si tous ses skills sont gardés ailleurs et s'il ne contient rien d'autre (hooks, agents, commandes, MCP). Sinon la page dit pourquoi la copie reste.
- Un état réglé à la main sur une ligne l'emporte.

## Debug et la vitrine {#debug}

*Debug* a une **vitrine** qui montre pour de vrai tout ce que xcluster sait dessiner (blocs d'affichage, fenêtres de question et de permission, questions en catégories, états de session, fenêtres de progression et d'échec, notifications) dans une session à part dont l'agent n'est jamais sollicité : rien n'est dépensé.

En dessous, un **soundboard** : chaque son des notifications (*a turn done*, *a job done*, *for you*, *a problem*, *ready*) et tous à la suite, joués sur l'ordinateur du cœur quoi que dise *With a sound*. Les réglages restent ouverts, depuis n'importe quelle interface.

## Mode autonome {#autonome}

Pour quand vous partez (3.9.0) : les sessions continuent et ce qu'elles demandent est décidé pour vous. Lancez-le avec `/autonome` ou *Autonomous mode* dans Ctrl+K : une popup demande pour combien de temps et chaque option ci-dessous (refusée : il ne démarre pas). `/autonome now` démarre avec les réglages, `/autonome clé=valeur` avec celles-ci (une fenêtre avec `for=8h` ou `until=07:30`). `/autonome every=23:00-08:00 nights=5` (ou *every night* dans la popup) crée une [programmation](page:tasks-schedules) chaque nuit. Vous pouvez aussi le demander à la session globale (« je pars » : elle vous demande d'abord les options, puis appelle son outil `autonome`). Avec `[autonome] idle_minutes` (60) il s'active seul après ce temps sans prompt de votre part tant que des sessions travaillent. Il couvre toutes les sessions : la globale, les sous-globales, les sous-sessions et les annexes.

La session globale reçoit la conduite à tenir : être critique sur ce qu'elle répond à votre place (vérifier la preuve, renvoyer un résultat faible), gérer seule jusqu'à la fin avec le choix sûr et réversible et une liste de ses décisions, vous laisser ce qui détruit ou sort de vos règles, et quand le mode finit si c'est connu. Avec `silent_minutes` (10, 0 : jamais) un agent sans aucun événement depuis ce temps est arrêté puis relancé sur sa conversation, dans la limite de `retries`.

**Un tour bloqué.** Des messages en attente derrière un tour sans signe de vie depuis `[sessions] stall_minutes` (10, 0 : jamais) : la raison est dite, puis une seule reprise. Une question ou une demande ouverte est mise à plus tard (liste en attente) ; un tour muet est interrompu une fois et le message suivant envoyé avec cette note (la seconde fois, `/kill-session` est proposé). Une compaction ou un outil en cours ne sont jamais coupés ; une interruption demandée pendant une compaction part une fois celle-ci finie. Les demandes de permission passent en tête de file. En mode autonome, la même limite vaut pour ce qui attend la session globale : sans décision à temps, cela va dans la liste en attente.

Une question ou une permission que le mode vous laisse va dans la [liste d'attente](page:permissions-models#later) : rien ne l'attend, et elles sont toutes remontrées à la fin du mode.

Dans cette popup, l'option de votre réglage est marquée `(default)` et présélectionnée : Entrée jusqu'au bout garde vos réglages. Un texte libre tapé sur *Other* (« tout refuser sauf les modèles ») est lu par la session de la popup, ou par la session globale (`Ctrl+G` dans le terminal, *Read by* ailleurs ; `[agent] interpret_by`) : elle ne rend que des valeurs, présélectionnées avec la ligne « interpreted from: ... », et rien n'est appliqué avant votre confirmation.

| Option | Choix (défaut en premier) | Effet |
|---|---|---|
| `permissions` | `global`, `deny`, `allow`, `auto` | la session globale juge / refusé avec « user away » / tout autorisé / le mode auto de Claude Code |
| `models` | `deny`, `allow`, `global` | un modèle ou un effort plus cher demandé par la session globale |
| `questions` | `later`, `recommended`, `global`, `mixed` | l'option recommandée comme hypothèse listée au retour / la même sans liste / la globale répond / la globale répond à ce qu'elle peut |
| `global_questions` | `wait`, `answer` | les questions de la session globale vous attendent, ou prennent leur option recommandée |
| `retries` | `0` (sans limite) | une session arrêtée relancée après 30 s, puis deux fois plus long à chaque fois (30 min au plus) |

Tant qu'il est actif, chaque écran (terminal, fenêtre, page web, téléphone) est verrouillé sous son tableau de bord : ses options sur une ligne, les compteurs (autorisés, refusés, répondus, donnés à la globale, en attente, relances), chaque session avec son état et ses tokens, les dernières décisions. Rien derrière n'est atteint. Quitter est demandé deux fois (terminal : `q` puis `y`) ; puis le récapitulatif : ce qui a été autorisé ou refusé, les hypothèses prises, les tokens dépensés. À la fin de sa fenêtre plus rien n'est décidé mais il reste verrouillé jusqu'à ce que vous le quittiez. Chaque décision est journalisée avec sa règle ; l'état survit à un redémarrage du cœur.

**Tant qu'il est actif**, seul un vrai blocage vous notifie (fin de la fenêtre, tout le travail fini, une question qui vous attend), ainsi que vos propres rappels : sur le téléphone quand l'un d'eux lit les notifications, sinon sur le bureau. Avec `questions = mixed`, la session globale vous laisse un choix de produit, ou irréversible : il attend dans sa popup et figure dans le récapitulatif. Hors du mode, *Global answers* (`Ctrl+G`) sur une popup des questions de la session globale la laisse choisir elle-même et dire quoi. Les popups de xcluster (celle-ci, un modèle coûteux) sont les vôtres : aucune session n'y répond.

## Astuces {#tips}

Avec [ui] `tips` (actif par défaut, Réglages > Notifications > *Tips*), xcluster vous signale une fois une `/commande` ou une action de la palette jamais utilisée ces 90 derniers jours : une astuce par heure au plus, seulement pendant que vous tapez des prompts, jamais en mode autonome. Les astuces déjà montrées sont gardées dans `<data>/tips.json`.

## Langue et vue traduite {#language}

La page Réglages > *Language* ([language] dans `config.toml`) règle la langue des réponses et la vue traduite.

| Réglage | Défaut | Effet |
|---|---|---|
| `answers` | `english` | `english` : chaque session répond en anglais télégraphique (moins de tokens) ; `user` : dans votre langue |
| `view` | `hybrid` | la politique de traduction : `off`, `local` (un moteur local), `model` (un petit modèle), `hybrid` (le moteur tout de suite, puis le modèle sur ce que vous lisez), `fallback` (le modèle seulement là où le moteur échoue) |
| `target` | `fr` | la langue que vous lisez ; les moteurs locaux ne connaissent que le français |
| `engine` | `bergamot` | `bergamot`, `opus-base`, `opus-big`, `argos`, `nllb-600m` |
| `model`, `daily_cap_usd` | `haiku`, `0.5` | le modèle de la vue (`haiku`, `sonnet`, `opus`) et son plafond de dépense par jour |
| `mt_dir` | `<data>/mt` | le dossier des moteurs (`models/`, `venv/`, `venv310/`) |
| `translate_*` | actifs | les parties traduites : réponses, titres, popups, rapports |
| `in_terminal`, `in_window`, `in_web` | actifs | les interfaces qui montrent la vue traduite |
| `prompts`, `prompt_engine` | off, `local` | vos prompts envoyés en anglais au modèle |

Un texte traduit porte une étiquette `(translated en→fr)`. Dans la fenêtre et la page, cliquez-la pour voir l'original ; dans le terminal, Ctrl+K > *Original*. Le code, les chemins, les nombres et les tableaux ne sont jamais traduits. Les traductions sont gardées dans `<data>/translations.json`.

### Glossaire {#glossary}

Aucun moteur ne traduit de lui-même les mots du glossaire : la même liste vaut pour chaque moteur local et pour le modèle, pour les réponses affichées comme pour vos prompts traduits.

| Entrée | Effet |
|---|---|
| `sub-global` | gardé tel quel |
| `parser = analyseur` | écrit ainsi en français, et retraduit dans vos prompts |
| `tree = arborescence (f)` | féminin : l'article devant est accordé |
| `-session` | un terme livré retiré |

- Livrés : les mots de xcluster, les applications xsuite, les termes courants des développeurs.
- Ajoutés tout seuls : les noms des sessions ouvertes, projets, catégories, étiquettes, fournisseurs, modèles. Un nom qui est un mot ordinaire n'est gardé qu'à côté de `session`, `project`, `category`, `tag`, `provider` ou `model`.
- Les vôtres : `[language] glossary` (Réglages > *Language*, ou `config.toml`), prioritaires sur les livrés ; lus sans redémarrage.
- Mots entiers seulement, toute casse, trait d'union ou espace, pluriel anglais compris ; drapeaux `(f)`, `(exact)`, `(fr2en)`.
- Une phrase dont le moteur casse les termes est retraduite puis réparée, sinon affichée en anglais : jamais un mot cassé.
- Une entrée modifiée ne retraduit que les textes qui contiennent son terme.

Un **rapport** (un fichier `.md` montré par une session) reçoit une copie traduite une fois tous ses paragraphes connus : *(translated en→fr)* sous le fichier l'ouvre (un clic dans le terminal, un lien dans la fenêtre, un bouton dans la page web). Les copies sont gardées dans `<data>/translations/`.
