+++
title = "Dépannage"
summary = "Les problèmes courants et où regarder : compilation, fenêtre, accès web, certificats, voix, application téléphone, journaux."
section = "guide"
order = 70
keywords = "dépannage problème erreur pare-feu port certificat avertissement qt fenêtre journal debug reconnexion cœur claude introuvable voix apk mise à jour"
+++

## Ça ne compile pas {#build}

- `find_package(utils)` échoue : libutils 4.0.0 ou plus est absent ou trop ancien ; installez-le (voir [Installation](page:install)).
- FTXUI ne se télécharge pas : la première configuration le récupère (réseau nécessaire) ; les suivantes le réutilisent.
- Trop de compilateurs à la fois figent l'ordinateur : utilisez `nice -n 19` et `--parallel 2` au plus.

## `--gui` dit qu'il n'y a pas de fenêtre {#window}

Le binaire a été compilé sans Qt6 Widgets (ou avec `-DXCLUSTER_GUI=OFF`), ou il n'y a pas d'affichage. Installez le paquet de développement Qt6 et recompilez ; l'interface terminal marche toujours.

## L'agent est introuvable {#agent}

xcluster lance `claude` (ou `qwen`, `opencode`, `codex`) par les noms de `[commands]`. Vérifiez `claude --version` et `xcluster auth list` : il dit quels fournisseurs sont prêts et pourquoi pas. Un fournisseur à clé demande `xcluster auth login <fournisseur>`.

## La page web ne se charge pas {#web}

- L'accès est-il ouvert ? En bas à droite de l'interface : `● web https://<adresse>:8787 · code ...` ; `xcluster web` donne l'état et pourquoi l'extérieur n'est pas joint.
- Le pare-feu peut bloquer le port (`[web] port`, 8787) : `firewall-cmd --add-port=8787/tcp`.
- L'app ne trouve pas l'ordinateur (*Search this network* vide) : l'accès web doit être ouvert, `[web] discovery` activé, le téléphone sur le même Wi-Fi, et l'UDP 8789 autorisé (`firewall-cmd --add-port=8789/udp`) ; un Wi-Fi invité bloque souvent les diffusions : tapez l'adresse.
- Le navigateur doit avoir une adresse privée d'un sous-réseau de l'ordinateur ; un nom public pointé vers le réseau local est refusé par conception.
- *Votre connexion n'est pas privée* : le certificat appartient à l'autorité de cet ordinateur. Approuvez-la une fois par appareil depuis la page de connexion (*trust this computer once*), ou sur cet ordinateur avec `xcluster web trust-ca`.
- Le code est refusé : 5 codes faux bloquent l'adresse 15 minutes et changent le code ; le nouveau code est sur l'ordinateur.
- Rien ne se passe après le code : l'appareil attend **votre accord** sur l'ordinateur (une fenêtre et une notification avec *Allow*).

## La voix ne marche pas {#voice}

Lancez l'action de palette *Voice: what is missing*. Le micro demande https dans un navigateur. `xcluster engines` dit quels moteurs sont prêts. Voir [Voix](page:voice). Rien n'est entendu : le micro est peut-être coupé ou au volume 0 (la barre de voix le dit, avec la commande : [Micro coupé](page:voice#muted)).

## L'application téléphone {#apk}

Une application plus ancienne que celle que sert l'ordinateur est bloquée par une fenêtre jusqu'à sa mise à jour (*Install* : elle télécharge `/app.apk` depuis l'ordinateur). Pas de notification ? Autorisez les notifications (Android 13+) et *Keep running in the background* dans *This device* ; certains constructeurs tuent les services d'arrière-plan : autorisez le démarrage automatique de l'application. Un ordinateur éteint ou hors réseau est inatteignable ; il n'y a pas de push Google. Voir [Notifications et application téléphone](page:notifications-apk).

## Reconnexion {#core}

Une fenêtre *Reconnecting* signifie que le cœur est perdu (tué, planté, en redémarrage) : elle réessaie à 1, 2, 4... 10 s d'écart, relance le cœur s'il a disparu et reprend les sessions. **Retry now** (`r` / Entrée) ou **Quit** (`q`). Si une autre version fait tourner le cœur (réinstallée pendant qu'il tournait), une nouvelle interface demande s'il faut le remplacer. Un cœur planté est normalement relancé par son surveillant (`[ui] restart_core`, activé) avant que vous ne voyiez quoi que ce soit ; désactivé, une interface le relance quand elle s'en aperçoit.

## Après une mise à jour ou un plantage {#restore}

Depuis la 3.5.0, les sessions reviennent seules après une mise à jour, un plantage ou un redémarrage de l'ordinateur : le menu de départ et la question de restauration ne s'affichent qu'après un vrai *Quit* (`[ui] restore = never` les laisse fermées).

Depuis la 3.24.0, une mise à jour ne coupe rien : chaque agent Claude Code est transmis tel quel à la nouvelle version (son tour, ses shells en arrière-plan, Monitors, sous-agents, permissions et questions en attente). Elle n'attend que les jobs et les agents qui ne peuvent pas être transmis (la barre les nomme). La mise à jour depuis la 3.23.1 ou avant est encore faite par l'ancienne version : elle coupe une dernière fois.

## La session globale a perdu ses outils xcluster {#mcp}

Claude Code ne relance jamais un serveur MCP arrêté. Depuis la 3.5.0, le cœur surveille celui de la session globale (il interroge toutes les 3 s) : vu, puis muet 90 s pendant que l'agent tourne, la session globale est relancée sur la même conversation (à la fin de son tour), signalé dans sa transcription ; une fois par 10 minutes au plus.

## Où sont les journaux {#logs}

| Quoi | Où |
|---|---|
| journal du cœur | `~/.local/share/xcluster/core.log` |
| conversations | `~/.local/share/xcluster/logs/<id>.jsonl` |
| service | `xcluster service logs` (le journal de l'unité utilisateur) |
| trace de debug | `[debug] enabled = true`, puis `debug.log` dans le dossier de données |
| ce qui a échoué | une fenêtre *ce que vous avez fait, où ça a échoué, l'erreur* avec **OK** / **Retry** |

Un rapport de bug peut inclure la trace de debug, la version et le commit affichés en bas de ce site.

## Réponses non traduites {#translate}

Réglages > *Language* montre l'état de la vue. `off: no local engine in ...` : le dossier de [language] `mt_dir` (`<data>/mt` par défaut) doit contenir `models/` avec le moteur (`bergamot-en-fr`...) et son Python (`venv310/` pour Bergamot, `venv/` pour les autres). Sans lui, `hybrid` n'utilise que le modèle, sous son plafond du jour ; une fois le plafond passé, plus rien de neuf n'est traduit jusqu'au lendemain. Un texte de code seul, ou déjà dans votre langue, n'est jamais traduit.
