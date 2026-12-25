+++
title = "Pièces jointes"
summary = "Envoyer fichiers, images et photos avec un prompt : où ils vont, ce qui est vérifié, et les réglages."
section = "concepts"
order = 80
keywords = "pièces jointes fichiers images photos téléversement trombone glisser déposer coller exif lien global_max caméra"
+++

## Joindre {#attach}

Fichiers, images et photos partent avec un prompt comme dans une messagerie : le **trombone** à côté du prompt (fenêtre, page web, application), le **glisser-déposer** sur le prompt, le **collage** (`Ctrl+V` d'une image ou de fichiers). Le terminal garde `@chemin`, et `Ctrl+V` colle les images et les fichiers copiés dans un gestionnaire de fichiers. Sur téléphone le sélecteur propose *Take a photo / video* (l'appareil photo, demandé une fois avec sa raison). Une pastille par pièce jointe s'affiche au-dessus du prompt avec un **✕** pour la retirer avant l'envoi.

Une image arrive à l'agent comme l'image elle-même (`[Image #N]`) ; tout autre fichier en `@chemin` (texte, code, PDF...). Le prompt de la transcription garde l'image en `[Image #N]` (la souris dessus : son aperçu ; un clic : ouverte) et un autre fichier en lien pour ouvrir ou télécharger.

**Les chemins nommés par un outil sont des liens.** Un chemin qui existe dans la ligne d'un outil ou dans son résultat (`Read(/tmp/x.png)`, `picture([Image: …/g-1.png])`) est souligné : un clic l'ouvre (une image dans `[ui] image_viewer`, sinon le programme du bureau), la souris sur une image l'affiche (terminal : dans un coin de la transcription ; fenêtre : une infobulle). La page web ne lie que les images, envoyées quand l'entrée contient leur chemin, jamais un fichier caché.

**Un gros fichier prend du temps : son popup le dit.** Après 0,4 s, dans la fenêtre et sur la page comme dans le terminal : *Importing nom*, ce qu'il fait (lecture, préparation de l'image avec `magick`, enregistrement), combien, et une barre quand le total est connu. Sur la page la barre suit l'envoi et **Cancel** l'arrête ; une connexion lente a son temps. La fenêtre importe en arrière-plan et continue. Sur la page un texte collé de plus de 200 Ko est joint en `pasted-text.txt` : un prompt aussi long bloque une page, et une requête prend 1 Mo au plus.

**Entrée pendant qu'une pièce s'importe encore : le prompt l'attend.** *sending… (waiting for the attachment)* prend sa place. Il part de lui-même une fois la pièce arrivée (fenêtre, terminal, page, appli). `Échap` (la page : **Cancel**) le garde, jamais envoyé sans elle.

## Ce qui est vérifié {#checks}

- **Téléversement** : le fichier est envoyé au cœur et stocké dans `<data>/attachments/<session>/<id>-<nom>` en mode `0600`, jamais exécutable. Le nom est assaini, le type est **deviné d'après le contenu** (un programme, ELF ou PE, est refusé), les images sont ré-encodées **sans EXIF** et réduites à `max_pixels` (demande ImageMagick).
- **Images d'un téléphone, de la page web ou d'un fichier lié** : l'agent sait d'où vient chacune, sa taille et son fichier (la taille d'origine si elle a été réduite). Codex et opencode reçoivent les fichiers (`--image`, `--file`). BMP, TIFF, HEIC et AVIF sont convertis en JPEG quand cet ordinateur sait les lire, sinon refusés. Les métadonnées (lieu, appareil) sont retirées, aussi sans ImageMagick et sur la copie d'une image liée.
- Seul un appareil authentifié téléverse ; une session ne lit que son propre dossier, qui part avec la session quand elle est supprimée pour de bon.
- **Lien plutôt que copie** : un fichier de **cet** ordinateur joint par son chemin devient un lien symbolique, rien n'est copié et l'original n'est jamais touché. Un téléphone ou un autre ordinateur téléverse toujours. `[attachments] link = false` le désactive.

## La session globale {#global}

Elle voit les pièces jointes dans `session_messages` (chemin, type, taille) et peut joindre des fichiers locaux avec `session_send` (`attachments: [chemins]`), seulement depuis le dossier du projet de la session et votre dossier personnel (aucun dossier caché, rien de xcluster lui-même), au plus `global_max` fichiers. `[attachments] global = false` l'interdit.

## Réglages {#settings}

`[attachments]` (page de réglages *Attachments*) : `enabled`, `max_mb` (20), `max_files` (10), `keep` (200 par session, les plus anciennes partent), `max_pixels` (2048), `strip_exif`, `dir`, `link`, `global`, `global_max` (5). Dans l'application Android le sélecteur système ne donne accès qu'aux fichiers choisis, donc aucune permission média n'est demandée.
