+++
title = "Commande vocale"
summary = "Parler à vos sessions : modes d'écoute, confirmation, cible, mots, vocabulaire, moteurs et phrase de réveil."
section = "guide"
order = 50
keywords = "voix micro appuyer pour parler mot de réveil ok claude parole écoute piper kokoro whisper parakeet moteurs vocabulaire"
+++

La voix est optionnelle et locale par défaut : `[voice] enabled = true`. Elle utilise les outils `voice-listen` (parole vers texte, sherpa-onnx) et `voice-say` (texte vers parole, Piper) ; l'action de palette *Voice: what is missing* liste ce qu'il reste à installer (outils, enrôlement, voix, modèles, clés d'API).

## Modes d'écoute {#modes}

| Mode (`[voice] mode`) | Écoute | Prompt |
|---|---|---|
| `push` | appuyer pour parler : `F5` démarre, `F5` arrête | chaque phrase entendue pendant l'écoute |
| `auto` | toujours ; `F5` met en pause / reprend | chaque phrase entendue |
| `wake` | toujours | seulement après la phrase de réveil (`wake_word = "ok claude"`) : *ok claude, liste les sessions* l'envoie ; la phrase seule arme l'écoute pendant `wake_seconds` |

`--voice auto|wake|push` le fixe pour une exécution. Le modèle de parole se charge au démarrage (environ 10 s). En mode `push` il se charge au premier `F5`, et 20 s après la fermeture par `F5` l'écoute s'arrête et le micro est libéré : le `F5` suivant le recharge. `only_me = true` n'accepte que votre voix enrôlée (`voice-enroll`).

## Confirmation {#confirm}

Ce qui est entendu s'affiche en direct dans la barre de voix, puis attend `confirm_seconds` (3) avec sa cible et un compte à rebours, avec les boutons **Send now**, **Drop**, **Correct** (ou Entrée, Échap, Ctrl+C). Une phrase sans lettre ni chiffre (`. ...`, le bruit d'un micro coupé) est ignorée : jamais affichée, jamais envoyée.

## Où elle va {#target}

Une transcription va à la session à l'écran **au moment de l'envoi** (mot d'envoi, touche ou fin du délai), pas au début de la parole : changez de session pendant l'attente et sa cible suit, affichée en direct. Plusieurs interfaces ouvertes (terminal, fenêtre, page web, téléphone) : la dernière utilisée. Aucune ouverte ou au premier plan (phrase de réveil depuis ailleurs) : la session globale.

Une session nommée dans la phrase l'emporte et ne change plus : `<session>: ...` (nom exact ou id) ou `session <nom> ...`. Avec `[voice] target = "global"` (réglages *Voice > Transcription goes to*), tout le reste va à la session globale. La session globale reçoit le texte marqué `[voice]`, redemande quand un mot semble mal entendu ou que la demande est ambiguë, et seules ses réponses sont lues à voix haute.

## Mots d'envoi et d'annulation {#words}

Dites seul un **mot d'envoi** (*envoie*, *valide*, *go*, *send*) ou un **mot d'annulation** (*annule*, *stop*, *cancel*) pendant qu'une transcription attend et il agit aussitôt. Casse, accents, ponctuation, traits d'union et espaces ne comptent pas (*vas y*, *vas-y*, *vasy*). Un mot assez proche est pris aussi :

| Accepté | Exemple |
|---|---|
| le même son en français | *envoi*, *envoyez*, *on voit*, *en voie* pour *envoie* ; *a nul*, *annulez* pour *annule* |
| mots de 4 à 7 lettres | 1 lettre fausse, en moins, en trop ou inversée |
| mots de 8 lettres et plus | 2 |
| mots de 3 lettres et moins | exact seulement |

La notification dit ce qui a été pris (`heard "on voit": send`). Le mot le plus proche l'emporte ; aussi proche d'un mot d'envoi que d'un mot d'annulation, ce n'est ni l'un ni l'autre et cela reste du texte. Quelques mots courants à une lettre près (*step*, *shop*, *annuel*, *envie*, *sens*, *sent*, *valise*, *vase*, *abord*, *cancer*) ne sont jamais pris, sauf si vous les mettez dans la liste. Un mot dans une phrase plus longue n'agit jamais. Sans rien en attente, seuls les mots exacts agissent. Les mots sont dans `voice-words.txt` du dossier de config (réglages *Voice > Voice words*), un par ligne sous `[cancel]` et `[send]`.

## Micro coupé {#muted}

`F5` avec le micro par défaut coupé ou au volume 0 affiche une erreur dans la session à l'écran avec la commande qui répare, et la barre de voix garde l'avertissement tant que cela dure (aussi quand il est coupé pendant l'écoute). L'état est lu avec `wpctl`, sinon `pactl` ; sans les deux, pas de vérification. xcluster ne réactive jamais le micro de lui-même.

## Vocabulaire {#vocabulary}

Les noms propres que la reconnaissance déforme sont réécrits avant l'affichage de la phrase : `vocabulary.txt` (réglages *Voice > Vocabulary*) associe un nom aux façons dont il est entendu (`libutils = lib utils, lib you tils`). Les noms de vos sessions, les projets de la carte de votre ordinateur et vos propres noms sont ajoutés tout seuls.

## Réponses à voix haute {#speech}

Les réponses de la session globale sont lues en résumé court, dans leur langue (`speak`, `summary_chars`). `F6` ou `Ctrl+C` (un prompt vide) l'arrête. `say_engine` choisit le moteur (`piper` local, `kokoro`, ou `elevenlabs` / `cartesia` en offre gratuite ; un moteur en échec retombe sur Piper) et `say_voices` la voix par langue.

## Moteurs {#engines}

`listen_model` choisit le reconnaisseur : `parakeet` local (français, anglais, mélangé), `whisper` (99 langues, plus lent), `kroko-fr` (français seul, en direct, le plus rapide), ou les API gratuites `groq` et `deepgram` (clé stockée par `xcluster auth login groq`). `xcluster engines` liste chaque moteur avec ses limites, son usage gratuit et s'il est prêt.

## La page web et le téléphone {#web}

La page web utilise le micro du navigateur (https obligatoire) : *tap to talk* ou *hands-free*, chaque phrase reconnue par le modèle de parole de l'ordinateur. Voir [Interfaces](page:interfaces).

## Phrase de réveil fenêtre fermée {#service}

`xcluster service enable` installe une unité systemd utilisateur dont le détecteur léger entend la phrase de réveil et ouvre xcluster avec la voix active. Rien de ce qui est entendu n'est gardé : l'audio passe par un anneau de 0,5 s écrasé sur place. Voir [Réglages](page:settings#service).
