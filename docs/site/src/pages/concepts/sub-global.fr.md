+++
title = "Sous-global par catégorie"
summary = "Une session responsable par catégorie qui pilote les sessions de sa catégorie et rend compte à la session globale ; démarrée seulement avec votre accord par défaut."
section = "concepts"
order = 30
keywords = "sous-global responsable catégorie lead_spawn lead_push leads max_leads ask auto off intégrer compiler git push"
+++

## L'idée {#idea}

Avec beaucoup de projets, la session globale sait tout et porte le contexte de tout. Un **sous-global** est le responsable d'**une catégorie** (par exemple `work`, `perso`, `tools`) : il ne connaît que cette catégorie, pilote les sessions de ses projets et rend compte à la session globale, qui garde la vue d'ensemble et parle au responsable plutôt qu'à chaque session.

```text
global
├── sous-global · work   ── session A, session B
├── sous-global · perso  ── session C
└── sous-global · tools  ── session D
```

Depuis la 3.0.0, un sub-global est un des types des [arbres de sessions](page:session-trees) : il peut aussi naître de `session_promote` ou `session_split`, et avoir des sub-globaux sous lui.

## Comment il démarre {#start}

- La session globale le démarre avec l'outil MCP `lead_spawn` (une catégorie, pourquoi il est utile maintenant, en option son dossier, son premier prompt et son modèle) quand une catégorie a plusieurs sessions actives ou un thème au long cours - jamais pour une seule session. Les catégories sont celles que pose `session_describe`.
- **Un au plus** par catégorie : redemandé, celui qui tourne est rendu. `[global] max_leads` (3) sous-globaux vivants à la fois au plus.
- C'est une sous-session nommée `lead-<catégorie>`, de cette catégorie, dans le dossier d'une de ses sessions ; elle coûte des tokens comme toute session. Son prompt système est celui des sous-sessions plus `templates/lead.md` (sa catégorie, ses droits).
- Il rend compte avec `report_status` ; sa première réponse revient à la session globale. Il se ferme comme toute session (`session_close`) une fois sa catégorie terminée.

## Réglage {#setting}

`[global] leads` (Réglages > Session globale > *Sous-globaux*) :

| Valeur | Ce qui se passe |
|---|---|
| `ask` (défaut) | la session globale propose, **vous décidez par une popup** (la catégorie, ses sessions, la raison) ; votre réponse lui revient en message |
| `auto` | démarré sans demander, dans la limite de `max_leads` (la session globale juge d'abord de l'utilité) |
| `off` | jamais : `lead_spawn` est refusé et la session globale pilote la catégorie elle-même |

Les deux réglages sont protégés : la session globale ne peut pas les changer.

## Droits {#rights}

| Il peut | Condition |
|---|---|
| lister, lire, envoyer un prompt, attendre, interrompre, fermer les sessions de sa catégorie (`session_list`, `session_status`, `session_read`, `session_send`, `session_wait`, `session_interrupt`, `session_close`) | sa catégorie seulement : une autre catégorie ou la session globale est refusée |
| les décrire (`session_describe` : description, tags) | la catégorie d'une session reste la sienne : l'en sortir, c'est vous ou la session globale |
| créer des tâches et des planifications pour elles (`task_add`, `schedule_add`...) | pour les sessions de sa catégorie seulement ; une tâche qui démarre une session suit `[agent] sub_spawn` |
| intégrer et compiler **une fois** pour sa catégorie | via l'[orchestrateur](page:orchestrator) (`heavy_run`) quand il est actif, pour que les compilations passent chacune leur tour |
| pousser (`lead_push`) | **seulement avec votre accord, demandé à chaque fois** : la popup montre `git status` et les commits qui partent ; `git push` lui-même est retiré à son agent |

Il ne peut changer ni les réglages, ni les autres catégories, ni la politique, ni les réglages protégés, ni démarrer un sous-global. Test : `tests/session/sub_global.py`.
