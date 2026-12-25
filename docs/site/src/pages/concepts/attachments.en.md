+++
title = "Attachments"
summary = "Send files, images and photos with a prompt: where they go, what is checked, and the settings."
section = "concepts"
order = 80
keywords = "attachments files images photos upload paperclip drag drop paste exif link global_max camera"
+++

## Attaching {#attach}

Files, images and photos go with a prompt like in a chat: the **paperclip** next to the prompt (window, web page, app), **drag and drop** onto the prompt, **paste** (`Ctrl+V` of a picture or files). The terminal keeps `@path`, and `Ctrl+V` pastes pictures and the files copied in a file manager. On a phone the picker offers *Take a photo / video* (the camera, asked once with its reason). A chip per attachment shows above the prompt with a **✕** to remove it before sending.

An image reaches the agent as the picture itself (`[Image #N]`); any other file as `@path` (text, code, PDF...). The prompt in the transcript keeps the image as `[Image #N]` (the mouse on it: its preview; a click: opened) and another file as a link to open or download.

**Paths named by a tool are links.** A path that exists in the line of a tool or in its result (`Read(/tmp/x.png)`, `picture([Image: …/g-1.png])`) is underlined: a click opens it (a picture in `[ui] image_viewer`, else the desktop's program), the mouse on a picture previews it (terminal: in a corner of the transcript; window: a tooltip). The web page links the pictures only, sent when the entry holds their path, never a hidden file.

**A big one takes time: its popup tells it.** After 0.4 s, in the window and on the page like in the terminal: *Importing name*, what it does (reading, preparing the image with `magick`, storing it), how much, and a bar when its total is known. On the page the bar follows the upload and **Cancel** stops it; a slow connection has its time. The window imports in the background and goes on. On the page a text pasted over 200 KB is attached as `pasted-text.txt`: a prompt that long stops a page, and a request takes 1 MB at most.

**Enter while one is still importing: the prompt waits for it.** *sending… (waiting for the attachment)* takes its place. It goes by itself once the attachment is in (window, terminal, page, app). `Esc` (the page: **Cancel**) keeps it unsent, never sent without it.

## What is checked {#checks}

- **Upload**: the file is sent to the core and stored in `<data>/attachments/<session>/<id>-<name>` with mode `0600`, never executable. The name is made safe, the type is **sniffed from the content** (a program, ELF or PE, is refused), images are re-encoded **without EXIF** and downscaled to `max_pixels` (needs ImageMagick).
- **Pictures from a phone, the web page or a linked file**: the agent is told where each came from, its size and its file (the full size when reduced). Codex and opencode get the files (`--image`, `--file`). BMP, TIFF, HEIC and AVIF are converted to JPEG when this computer can read them, else refused. Metadata (place, camera) is dropped, also without ImageMagick and from the copy of a linked picture.
- Only an authenticated device uploads; a session reads only its own folder, which goes with the session when it is deleted for good.
- **Link instead of copy**: a file of **this** computer attached by its path becomes a symlink, nothing is copied and the original is never touched. A phone or another computer always uploads. `[attachments] link = false` turns it off.

## The global session {#global}

It sees attachments in `session_messages` (path, type, size) and may attach local files with `session_send` (`attachments: [paths]`), only from the project folder of the session and your home (no hidden folder, nothing of xcluster itself), at most `global_max` files. `[attachments] global = false` forbids it.

## Settings {#settings}

`[attachments]` (settings page *Attachments*): `enabled`, `max_mb` (20), `max_files` (10), `keep` (200 per session, the oldest go), `max_pixels` (2048), `strip_exif`, `dir`, `link`, `global`, `global_max` (5). In the Android app the system picker gives access to the picked files only, so no media permission is requested.
