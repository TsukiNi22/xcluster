# Attachments

Files, images and photos go with a prompt, like in a chat: the **paperclip** next to the prompt (the window, the web page, the app),
**drag and drop** on the prompt, **paste** (Ctrl+V of a picture or of files); the terminal keeps `@path` and the image paste.

- **What the agent gets**: an image as the picture itself (like the image paste of the terminal: `[Image #N]`), any other file
  as `@path` (text, code, PDF...). The prompt in the transcript keeps `[Image #N]` (the mouse on it: its preview, a click:
  opened) and a link per other file (open / download).
- **Pictures from a phone, the web page or a linked file**: the agent is told where each came from, its size and its file
  (the full size when it was reduced). Codex and opencode get the files (`--image`, `--file`). BMP, TIFF, HEIC and AVIF are
  converted to JPEG when this computer can read them, else refused. Metadata (place, camera) is dropped, also without
  `magick` and from the copy of a linked picture.
- **A big one takes time: its popup tells it** (after 0.4 s, in the window and on the page like in the terminal): *Importing name*, what it does
  (reading, preparing the image with `magick`, storing it), how much, a bar when its total is known. On the page the bar follows the upload and
  **Cancel** stops it; a slow connection has its time (32 KB/s at least assumed). The window imports in the background, the window goes on; a picture
  of the clipboard is taken as its source gives it (never decoded to be coded again). On the page a text pasted over 200 KB is attached as
  `pasted-text.txt` (a prompt that long stops a page, and a request takes 1 MB at most).
- **The picker**: web page: *Files*, *Photo library*, and on a phone *Take a photo / video* (the camera); the window: a file dialog
  (several files, an images filter); the app: the Android picker (+ the camera, asked once with its reason; the files picked need no
  permission). A chip per attachment above the prompt (thumbnail or icon, name, size, a **✕** to remove it before sending).
- **Upload** (copy): the file is sent to the core and stored in `<data>/attachments/<session>/<id>-<name>` (`[attachments] dir`),
  `0600`, never executable; the name is made safe, the type is sniffed from the content (a program - ELF / PE - is refused), images are
  re-encoded without their EXIF and downscaled to `max_pixels` (ImageMagick `magick`). Only an authenticated device uploads; a
  session reads only its own folder; the folder goes with the session when it is deleted for good.
- **Link instead of copy**: a file of THIS computer attached by its path (a symlink, nothing copied; the original is never touched or
  removed): the window and the page opened on this computer offer *Link / Copy* (a browser never tells the path of a file: the page asks
  it); a phone or another computer always uploads. `[attachments] link = false` turns it off.
- **The global session** sees the attachments in `session_messages` (path, type, size) and may attach local files to a prompt with
  `session_send` (`attachments: [paths]`): only the project folder of the session and the home of the user (no hidden folder, nothing
  of xcluster itself), at most `global_max` files; `[attachments] global = false` forbids it.
- **Settings** (page *Attachments*, `[attachments]`): `enabled`, `max_mb` (20, per file), `max_files` (10, per prompt), `keep` (200 per
  session, the oldest go), `max_pixels` (2048, 0: as it is), `strip_exif`, `dir`, `link`, `global`, `global_max`.
- **Not in the app**: the system picker gives access to the files picked only, so `READ_MEDIA_IMAGES` is not requested.
