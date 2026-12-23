+++
title = "Équipe de fournisseurs et relecture croisée"
summary = "Plusieurs fournisseurs sur une tâche, chaque partie sur le fournisseur de son rôle, et les changements d'une session relus par un agent d'un autre fournisseur ; les deux désactivés par défaut."
section = "concepts"
order = 35
keywords = "équipe rôles fournisseur rôle badge relecture croisée review_request review_with codex claude ollama second avis politique auto on_demand"
+++

## L'idée {#idea}

Chaque fournisseur a ses forces et son prix. Une **équipe** découpe une tâche par rôle - un modèle premium planifie, un autre fournisseur code, un petit modèle local fait les parties mécaniques - et une **relecture croisée** fait relire les changements d'un agent par un agent d'un autre fournisseur, qui n'a pas les mêmes angles morts. Les deux sont dans **Réglages > Model policy** (`[policy]`, protégés : la session globale ne les change jamais) et sont **désactivés par défaut**.

## Équipe par rôles {#team}

| Réglage | Effet |
|---|---|
| `team` (`false`) | activé : la session globale découpe une tâche par rôle et lance chaque partie avec `session_spawn` `role`, sans backend : celui de son rôle |
| `roles` (`[]`) | `rôle=<fournisseur>[/<modèle>]`, n'importe quel nom de rôle : `plan=anthropic/opus`, `code=codex`, `review=anthropic/sonnet`, `cheap=ollama/qwen3` |

- Un `backend` donné avec le rôle l'emporte ; un rôle inconnu garde le backend par défaut. Avec `team` désactivé, `role` n'est qu'une étiquette.
- Le rôle s'affiche en **badge discret** sur la ligne de la session (`code·codex`, atténué, à côté de sa catégorie) dans le terminal, la fenêtre et la page web ; il est gardé avec la session.
- L'outil `models_policy` donne les rôles à la session globale en direct (`team`, `roles`, `cross_review`, `review_with`).

## Relecture croisée {#review}

| Réglage | Effet |
|---|---|
| `cross_review` (`off`) | `off` : aucune ; `on_demand` : l'outil `review_request` ; `auto` : aussi après chaque tour qui a changé le dépôt git d'une session |
| `review_with` (vide) | le relecteur `<fournisseur>[/<modèle>]` ; vide : le rôle `review`, sinon un autre fournisseur que celui de la session (`codex` pour une session Claude s'il est installé, sinon `anthropic`) |

- `review_request` (`session`, `focus`, `backend`) met en file une **tâche à usage unique** : une session `review-<nom>` de rôle `review`, dans le dossier de la session, qui lit `git status`, `git diff HEAD` et les derniers commits et **ne modifie rien**, puis liste les vrais problèmes avec `fichier:ligne` et la correction, les pires d'abord.
- Sa réponse va à la session relue sous la forme `[review by <backend> of your changes]` : elle vérifie chaque point (le relecteur peut se tromper), corrige ce qui est juste et dit ce qu'elle n'a pas changé et pourquoi. La session du relecteur est fermée ensuite.
- Qui peut demander : vous et la session globale pour toute session, un [sous-global](page:sub-global) pour les sessions de sa catégorie, une sous-session pour ses propres changements seulement.
- `auto` : l'état du dépôt (son commit, ses fichiers changés et leur contenu) est gardé au démarrage d'une session et à la fin de chaque tour ; un tour qui l'a changé est relu de lui-même. Jamais relus : la session globale, un sous-global, un relecteur, un tour interrompu ou en erreur, et le tour qui suit une relecture (ses corrections) - pas de boucle.
- Une relecture coûte une session à elle : `on_demand` est le choix économique, `auto` convient à un projet où chaque changement compte.

Test : `tests/manager/team_review.py`.
