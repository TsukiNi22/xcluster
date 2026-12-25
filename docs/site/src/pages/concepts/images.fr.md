+++
title = "Génération d'images"
summary = "Les sessions font des images avec image_generate : OpenAI, Google Imagen / Gemini, xAI, Stability, Replicate, fal, Black Forest Labs, un ComfyUI ou un Ollama local ; désactivé par défaut, demandé à chaque fois."
section = "concepts"
order = 36
keywords = "images génération d'images image_generate openai gpt-image-2.6-flare google gemini imagen xai grok stability replicate fal flux bfl comfyui ollama local workflow max_per_day ask maquette icône illustration"
+++

## L'idée {#idea}

Une session qui a besoin d'une maquette, d'une icône ou d'une illustration la demande avec l'outil MCP `image_generate` (une sous-session de n'importe quel agent, un sous-global ou la session globale). xcluster lance le fournisseur de **Réglages > Images** (`[images]`, protégé : la session globale ne le change jamais) et écrit l'image dans un fichier. C'est **désactivé par défaut**, et chaque image vous est **demandée d'abord**, sauf si vous le coupez.

## Réglages {#settings}

| Réglage | Ce qu'il fait |
|---|---|
| `enabled` (`false`) | activé : `image_generate` marche et fait partie des outils des sous-sessions (à leur prochain démarrage) |
| `provider` (`openai`) | le fournisseur utilisé quand la session n'en nomme aucun (ci-dessous) |
| `model` (vide) | vide : le modèle par défaut du fournisseur |
| `size` (`1024x1024`) | `LARGEURxHAUTEUR` ; les fournisseurs qui prennent un format reçoivent le plus proche |
| `ask` (`true`) | chaque image vous est demandée (Autoriser / Refuser) avec son prompt ; `false` : faite tout de suite (une confirmation d'abord) |
| `max_per_day` (`20`) | images par jour, toutes sessions confondues, seulement celles faites ; `0` : sans limite |
| `dir` (vide) | où va une image quand la session ne nomme pas de fichier ; vide : `~/.local/share/xcluster/images` |
| `url` (vide) | le serveur du fournisseur ; vide : le sien |
| `workflow` (vide) | ComfyUI : un workflow à vous exporté au format API |
| `timeout` (`180`) | secondes pour une image |

## Fournisseurs {#providers}

| Fournisseur | Modèle par défaut | Clé |
|---|---|---|
| `openai` | `gpt-image-2.6-flare` (`gpt-image-2.6-sunburst` aussi) | celle du fournisseur `openai` ; aucune avec une `url` à vous (LocalAI, un proxy) |
| `google` | `gemini-3.1-flash-image` ; un modèle `imagen*` répond par Imagen | `xcluster auth login google` (une clé AI Studio) |
| `xai` | `grok-imagine-image-2.0` | `xcluster auth login xai` |
| `stability` | `core` (`ultra`, `sd3*` aussi) | `xcluster auth login stability` |
| `replicate` | `black-forest-labs/flux-schnell`, n'importe quel `owner/model` | `xcluster auth login replicate` |
| `fal` | `fal-ai/flux/schnell`, n'importe quel modèle fal | `xcluster auth login fal` |
| `bfl` | `flux-pro-1.1` (Black Forest Labs) | `xcluster auth login bfl` |
| `comfyui` | le premier checkpoint du serveur ; `model` un nom de checkpoint | aucune : local, `http://127.0.0.1:8188` |
| `ollama` | `x/z-image-turbo` (un modèle d'images d'Ollama, expérimental chez lui) | aucune : local, `http://localhost:11434` |

- Les clés sont rangées comme les autres (le trousseau, sinon `credentials.json`) : `xcluster auth list` les montre ; ce ne sont pas des backends d'agent.
- ComfyUI : sans `workflow`, un graphe texte-vers-image simple (le checkpoint, le prompt, la taille, 20 étapes) ; avec un workflow, `%prompt%`, `%width%`, `%height%` et `%seed%` y sont remplacés, et la première image de sa sortie est prise.

## L'outil {#tool}

`image_generate` prend `prompt` (obligatoire, 4000 caractères au plus), `provider`, `model`, `size`, `out` et `view`.

- `ask` activé : la réponse est `{asked}` tout de suite ; vous avez une popup avec le prompt à côté d'Autoriser / Refuser ; sur Autoriser l'image est faite et son chemin revient à la session en message `[reply]`, sur Refuser on lui dit que rien n'a été fait.
- `ask` désactivé : l'image est faite pendant l'appel et la réponse porte `path`, `provider`, `model`, `bytes`, `mime` et la `note` du fournisseur (son prompt révisé) ; `view: true` ajoute l'image elle-même pour que l'agent la voie.
- `out` : un fichier dans le dossier de la session (relatif ou absolu), son extension suivant l'image (`.png`, `.jpg`, `.webp`) ; ailleurs, un dossier caché ou un `..` qui en sort : refusé. Sans `out` : le dossier des images, nommé d'après la date et le prompt.
- Chaque image, faite ou ratée, est notée dans `images/log.jsonl` du dossier de données (sa session, son fournisseur, son modèle, son prompt, son chemin) : `max_per_day` la compte.

## Sécurité {#security}

- La clé arrive au script dans son environnement, jamais sur une ligne de commande ni dans un fichier ; le script (`image-generate.py` du dossier de données, écrit par xcluster) n'utilise que la bibliothèque standard de Python.
- Toute la section `[images]` est protégée : une session ne peut ni l'activer, ni couper les questions, ni pointer `url` ou `workflow` ailleurs.
- Chaque image peut coûter sur le compte du fournisseur : gardez `ask` activé, ou un `max_per_day` bas.

Test : `tests/desktop/images.py`.
