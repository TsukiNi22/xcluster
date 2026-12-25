+++
title = "FAQ"
summary = "Réponses courtes : données et vie privée, agents et modèles, accès de l'extérieur, plateformes, questions courantes."
section = "resources"
order = 30
keywords = "faq questions vie privée données licence mit ollama windows mac iphone gratuit extérieur bypass tokens coût"
+++

## Données et vie privée {#privacy}

**xcluster envoie-t-il mes données quelque part ?** Aucune télémétrie. Le seul trafic réseau est ce que vous lancez : vos agents parlent à leur fournisseur (Anthropic, OpenAI, Ollama sur votre machine...), les API de voix optionnelles (`groq`, `deepgram`, `elevenlabs`, `cartesia`) que vous avez configurées, le point d'accès d'usage de claude.ai lu avec votre jeton Claude Code, et l'accès web que vous avez ouvert. Cette documentation est servie par votre propre ordinateur et n'utilise aucune ressource externe.

**Où sont mes conversations ?** Sur votre ordinateur, dans le stockage propre de l'agent et dans `~/.local/share/xcluster/logs/`. Voir [Formats de données](page:data-formats).

**Que lit la session globale ?** La carte de votre ordinateur (`machine.md`) est lue par elle et donc envoyée à son fournisseur d'API ; l'historique des prompts garde en clair ce que vous avez tapé dans votre dossier de données. Voir [Sécurité](page:security#privacy).

**Est-ce conforme au RGPD ?** Le RGPD encadre le traitement de données personnelles par un responsable de traitement. xcluster est un logiciel que vous exécutez vous-même : ses données restent sur votre ordinateur, aucun service de notre part ne les reçoit, donc il ne s'applique pas à xcluster lui-même. Il s'applique toujours à ce que vous faites avec les fournisseurs que vous connectez.

## Agents et modèles {#agents}

**Ai-je besoin de Claude ?** Non : Claude Code est le pilote par défaut et le complet, mais Ollama (local), les points d'accès compatibles Anthropic, ceux compatibles OpenAI (Qwen Code), opencode et le CLI OpenAI Codex fonctionnent aussi. La session globale a besoin d'un fournisseur du pilote claude.

**Pourquoi la session globale tourne-t-elle en `bypassPermissions` ?** Elle orchestre : demander avant chaque outil irait contre le but. Les outils qu'elle détient sont bornés et les réglages protégés sont hors de sa portée ; vous pouvez mettre `[global] permission_mode = "auto"` pour qu'elle demande. Voir [Permissions](page:permissions-models).

**Combien ça coûte ?** xcluster est gratuit (licence MIT) ; les modèles coûtent ce que facture leur fournisseur. Les panneaux *Tokens*, *Cost* et *Usage* et `/usage` l'affichent (`/usage` : des portées imbriquées - la session qui demande (nommée), cette exécution de xcluster (toutes les sessions de cette instance depuis le démarrage de son cœur), cette instance (toutes ses exécutions), xcluster sur toutes les instances de l'ordinateur - et par fenêtre du compte - tokens, ceux que comptent les limites, le coût estimé et la part des fenêtres 5 h / 7 j, dans un tableau aux coins arrondis avec une jauge par fenêtre - puis un tableau compact par instance, la principale et les indépendantes, arrêtées comprises, avec un total sous un séparateur qui reste visible pendant que ses lignes défilent quand il y en a trop ; les sessions fermées ou archivées, Claude Code hors de xcluster et ce qui a été dépensé depuis un autre ordinateur (en % seulement) ont leurs propres lignes, et les lignes font le total ; la fenêtre défile aux flèches, PgUp / PgDn et à la molette), `/context` le contexte d'une session dans une fenêtre (une jauge colorée selon son niveau, ce qui le remplit partie par partie, les tokens et le coût de ses tours ; `/context all` ou Tab : toutes les sessions de cette instance, la globale et ses sous-sessions, côte à côte avec leur somme), et `[limits]` le plafonne par jour, semaine et mois.

**Où partent mes tokens ?** `/tokens` (palette *Token statistics*, `xcluster tokens`, l'outil MCP `token_stats`, la session Stats avec `F10`) les répartit aujourd'hui / 7 jours / 30 jours / depuis toujours : par type (entrée, cache écrit, cache lu, sortie, réflexion), par origine du tour (vos prompts, la communication entre sessions, les rappels de xcluster, les réveils keep-warm, les compactages, les tours lancés par l'agent lui-même), par partie du contexte (prompt système, outils, MCP, mémoire, skills, messages), par outil (natif, MCP, MCP de xcluster, skills, agents), par session, modèle et jour, avec les tours les plus lourds et les points chauds (ce qui pèse le plus et ce qui dépenserait moins). La session Stats ajoute **Features** (chaque outil xcluster, skill, action de la palette et `/commande` utilisés sur 7 / 30 jours, ceux jamais utilisés) et **Bypasses** (attentes par polling, commandes lourdes hors de la file, tours sans liste, code fait en direct). `/tokens export pdf` (ou `md`, `html`, `json`, `rtk`) écrit un rapport dans `~/.local/share/xcluster/exports/`.

## Utilisation {#using}

**Catégorie ou tag ?** Une catégorie par session (son étiquette principale), plusieurs tags. Les deux vivent dans la [taxonomie](page:taxonomy).

**Comment repartir de zéro ?** Palette *Start over* : toutes les sous-sessions vont à la corbeille, les tâches en file s'arrêtent et la session globale reçoit une nouvelle conversation. *Wipe everything (sensitive)* ne garde rien : sessions, corbeille, historique et les conversations que Claude Code en gardait écrasés avec des zéros, puis supprimés.

**Une session est bloquée.** `Ctrl+C` arrête le tour (le prompt vide : un prompt écrit est d'abord vidé). L'interruption aboutit toujours : un tour que l'agent ne termine pas en 5 s laisse la session inactive, la ligne disant pourquoi. Un agent qui n'a rien répondu : interrompre encore une fois l'arrête, et le prompt suivant le relance sur sa conversation. F4 (`/retry`, `/continue`) réessaie un tour en échec avec sa raison, ou reprend après votre interruption. Il s'affiche en une ligne (`↻ Retry · raison`, `▸ Continue`), le texte complet dans les détails. Un tour fini normalement ne propose ni l'un ni l'autre. Une session qui s'est arrêtée est relancée sur sa conversation. Un agent sourd à l'interruption : `/kill-session` (ou `/kill-session <nom>`) l'arrête de force et garde la session ouverte, sa conversation, son brouillon et sa file ; la file est retenue jusqu'à votre prochain prompt ou `/continue-work`. Les tâches lourdes de `xcluster-run` lancées dans son shell s'arrêtent avec lui (la ligne dit comment les relancer), celles du cœur continuent, et un processus détaché est listé, pas tué. La ligne d'état dit ce qui tourne (une compaction, un nouvel essai de l'API) au lieu du seul *waiting for the model*.

**Deux sessions peuvent-elles partager un dossier ?** Oui ; ce sont des processus indépendants, donc elles peuvent se marcher sur les fichiers comme deux terminaux. Utilisez un fork, un worktree ou une session par dossier.

## Accès de l'extérieur {#outside}

**Puis-je l'utiliser depuis mon téléphone loin de chez moi ?** Oui : `[web] remote = tailscale` (recommandé : rien n'est ouvert à Internet) ou `router`. L'application Android suit toute seule. Voir [Interfaces](page:interfaces#web) et [Sécurité](page:security).

**Y a-t-il une application iPhone ?** Non : la page web fonctionne dans le navigateur de l'iPhone, avec les étapes du certificat sur la page de connexion.

## Plateformes {#platforms}

**Quels systèmes ?** Linux : Fedora et Debian / Ubuntu sont documentés. La fenêtre demande Qt6, la voix ses outils locaux, l'application téléphone le SDK Android à la compilation.

**Où signaler un bug ?** Sur le dépôt, avec la version et le commit affichés en bas de cette page et, si utile, la trace de debug (`[debug] enabled = true`).
