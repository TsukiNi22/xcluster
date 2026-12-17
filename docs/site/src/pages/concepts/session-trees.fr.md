+++
title = "Arbres de sessions et politiques"
summary = "Global, sous-global, sous-session et annexe : chaque global et les sessions sous lui forment un arbre, une politique décide qui peut agir sur qui, et une session peut être promue, rétrogradée, déplacée ou découpée."
section = "concepts"
order = 28
keywords = "arbre arbres type global sous-global sub-global sous-session sub-session annexe neutre scratch parent enfant session_policy parent-child cross-tree annex_to_global promote demote split reparent request_split orchestration ultra hybrid compact"
+++

## Les types {#kinds}

Depuis la 3.0.0, chaque session a un **type** et, sous le sommet, un **parent** :

| Type | Parent | Enfants | Ce que c'est |
|---|---|---|---|
| global | aucun (une racine) | oui | le sommet d'un arbre ; `g` est le principal (voix, contrôle à distance, réglages globaux) |
| sub-global | un global ou un sub-global | oui, à toute profondeur | un responsable (`lead_spawn` en crée un sous le global qui l'a demandé) |
| sub-session | un global ou un sub-global | non | un exécutant |
| annexe | aucun | non | à part, hors de tout arbre ; la session **neutre** en est une |

Un global et tout ce qui est sous lui forment **un arbre**. Les arbres sont isolés les uns des autres.

```text
global (g)                       global (autre)        Annexes
├── sub-global · work            └── sub-session        ├── notes
│   ├── sub-session A                                   └── scratch (neutre)
│   └── sub-session B
└── sub-session C
```

Qui devient l'enfant de qui :
- `session_spawn` d'une session : l'enfant de la session qui l'a lancée.
- `xcluster spawn` lancé dans le shell d'une session : l'enfant de cette session.
- Une session créée dans une interface : ce que dit le formulaire (une annexe par défaut).

## En créer une (Ctrl+T) {#new}

Le formulaire de nouvelle session (Ctrl+T dans le terminal et la fenêtre, *New session* dans la page web et l'app) a un champ **type** (session (annexe) / sub-session / sub-global / global). Un choix du **parent** apparaît pour une sub-session ou un sub-global ; il liste les globaux et les sub-globaux.

| Dossier | Type | Où elle tourne |
|---|---|---|
| vide | annexe | une session **neutre** dans un dossier scratch à elle, `<dossier de données>/scratch/<id>` (un nouveau à chaque fois, gardé à sa fermeture) |
| vide | global | votre dossier personnel |
| vide | sub-* | le dossier de son parent |
| donné | tous | ce dossier |

## Qui peut agir sur qui {#policy}

`[sessions] session_policy` (Réglages > Sessions) décide quelle session peut agir sur quelle autre. Agir, c'est envoyer, lire une conversation, lancer, fermer, changer le modèle / mode / permissions, les tâches et les épingles, par les outils MCP et le CLI `xcluster` lancé dans le shell d'une session. **Vous n'êtes jamais limité**, depuis une interface ou le CLI hors d'une session.

| Valeur | Permis (chaque niveau s'ajoute au précédent) |
|---|---|
| `parent-child-strict` | un parent sur ses propres enfants ; un enfant ne fait que répondre à son parent (un message reçu, ses rapports) |
| `parent-child` (défaut) | pareil, et un enfant peut écrire le premier à son parent |
| `siblings` | aussi les sessions de même profondeur du même arbre (cousins compris) |
| `all-levels` | toute session du même arbre |
| `cross-tree` | entre arbres aussi, globaux compris (ce que toute session atteignait avant la 3.0.0) |

Les rapports et les réponses à un message passent toujours. Un appel refusé dit quelle politique l'a refusé. À partir de `siblings`, une sub-session reçoit aussi les outils pour voir et écrire aux sessions qu'elle peut atteindre (`session_list`, `session_status`, `session_read`, `session_send`).

`[sessions] annex_to_global` dit sur quoi une annexe peut agir : `none` (défaut), `globals`, ou `sub-globals` (les globaux et les sub-globaux). Avec `cross-tree` il n'a pas d'effet : il est grisé avec *already allowed by policy: cross-tree*.

> [!WARNING]
> **Changement incompatible de la 3.0.0.** Le défaut `parent-child` empêche une session d'agir hors de sa propre branche. La session globale n'atteint plus les annexes créées dans les interfaces. Mettez `session_policy = "cross-tree"` pour garder l'ancien comportement.

## Promouvoir, rétrograder, déplacer, découper {#change}

| Outil (MCP) | CLI | Effet |
|---|---|---|
| `session_promote` | `xcluster tree promote <s>` | une sub-session devient un sub-global (même conversation) |
| `session_demote` | `xcluster tree demote <s> [reattach\|close]` | un sub-global devient une sub-session ; ses enfants vont à son parent (défaut) ou sont fermés |
| `session_reparent` | `xcluster tree reparent <s> [parent] [type]` | un nouveau parent, un changement de type dans les règles |
| `session_split` | `xcluster tree split <s> <nom> <prompt>` | de nouveaux enfants sous une session, chacun avec un brief écrit (pas de fork de conversation) |
| `session_request_split` | | demandé par une sub-session elle-même : son parent décide |

- Seuls le **parent** de la session, le **global de son arbre** ou vous pouvez les appeler.
- Une session occupée change à la **fin de son tour en cours**, jamais au milieu.
- `[agent] orchestration` : `ultra` les applique tout de suite ; `hybrid` et `compact` **vous demandent d'abord** par une fenêtre. Vos propres changements ne vous sont jamais demandés.
- Les limites restent : `[global] max_leads`, `[global] leads`, `[agent] sub_spawn_cap`.
- Les sessions concernées (celle déplacée, ses enfants, son ancien et son nouveau parent) reçoivent une note cachée avec leur nouvelle place, leurs droits et leurs outils ; ce n'est pas un tour de leur conversation.
- xcluster **suggère** un découpage au parent d'une sub-session quand son contexte est plein à 70 %, que son tour dure 45 min ou que 4 tâches l'attendent (une fois par 6 h au plus). Il ne découpe jamais seul.

## Dans les interfaces {#views}

- **Liste et grille** (terminal, fenêtre, page web, app) : une barre d'en-tête par arbre (le nom de son global), le groupe **Annexes** toujours en bas, les sessions neutres à sa fin. Les barres apparaissent dès qu'il y a deux groupes.
- **Graphe** : une racine par arbre ; les annexes dans un groupe *Annexes* à part.
- **Badges de type** (3.5.0) : une icône et une couleur par type - racine `◆` or, global `◈` sarcelle, sous-global `◇` bleu, sous-session `▹` gris, annexe `◌` sable - avant le nom dans les listes, un badge dans l'en-tête.
- **Vues partagées par type** (3.1.0) : les panneaux du panneau latéral et l'élément épinglé replié appartiennent à un type ; changés sur une session, toutes les sessions de son type suivent, en direct. Le travail d'une session (modèle, mode, dossier, maintien au chaud) reste le sien.

## Migration {#migration}

Le `state.json` d'une version plus ancienne est placé une fois à sa lecture :
- le global reste un global ;
- un responsable devient un sub-global du global principal ;
- une session lancée par une session connue devient son enfant ;
- toute autre session devient une sub-session du global principal.

Rien à faire à la main. Seul le défaut `parent-child` change ce qui est permis (voir l'avertissement plus haut).
