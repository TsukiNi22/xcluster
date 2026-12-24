# Web access

A browser of the same network (a phone, a tablet, another computer of the LAN) drives xcluster: the sessions and
their state, the transcript, a message sent to any session, Stop, the permissions (Allow / Deny) and the questions of
the agents, a new session, a session closed.

- **The prompt**: Enter sends, Shift+Enter is a new line; on a phone (the app, a touch screen) Enter is a new line and
  only the Send button sends.
- **Views** (its header; a tab bar on a phone): *Chat* (a session and its conversation), *Grid* (every session as a
  card: its state and face, its model and folder, its last messages, its turn, a message sent to it from the card),
  *Board* (your dashboard: tiles moved by drag and drop or ◀ ▶, sized S / M / L, hidden; kept in this browser), *Hub*
  (a graph: the global session in the middle, the sessions around it, colored by their state; moved by a drag, the
  arrows or a finger, zoomed by the wheel, `a` / `e`, two fingers or its + − buttons, double click / ⌂: the whole
  graph; its view kept on this device; a node clicked opens its session; the notes - no sub-session, the keys - at the
  bottom), *Tree* (the sessions by project folder). Its colors are the ones of the style of xcluster (*This device* may keep its own light / dark).
- **Every screen size** (from a 320 px phone to a TV, upright or on its side): on a narrow phone the tab bar keeps
  *Sessions, Chat, Grid, Alerts, Settings* and puts the rest under *⋯ More*; the bar of a session holds its name and one
  line of details (a tap shows them all); the answers of the agents drawn as markdown (headings, lists, quotes, code
  with its copy button, tables scrolled sideways); a popup of questions takes the room it needs (on a phone on its
  side: the top bar and the tabs hidden while it is open). `tests/web/layout_audit.py` checks every screen of the page at
  seven sizes in Firefox: nothing overlapping, off the screen, spilling, cut, squeezed or too small to touch.
- **Notifications**: a center (🔔, the notices, unseen ones counted; a click opens the session) and the notifications
  of the browser while the page is not in front (a session finished, waiting for you, an error).
- **Settings** (⚙): every page of the settings of xcluster (saved in its config.toml) and *This device* (its
  name, its theme, its view, its voice). A code block: its *copy* button (on hover; always shown on a phone) or a
  click copies it - the clipboard of the browser (https), of the app, else a hidden field copied (plain http too).
  Every clickable thing answers the mouse (hover, press, keyboard focus); the terminal lights what the mouse is
  over (its background, bold).
- **Android app** (built with the binary when the Android SDK is there: `cmake --install`, `setup.sh install xcluster`
  and a core of a new version build it, `xcluster app install` puts it on a phone plugged in; `android/build.sh`, no
  Gradle; signed by a key of its own, `~/.config/xcluster/android/release.jks`): offered by the page on Android
  (`/app.apk`; edge to edge on Android 15: its page kept out of the status bar, the notch, the navigation bar and the
  keyboard; its *Chat* tab: the last chat opened, the global session at first; *Sessions*: the list; *This device*:
  the app - version, build, this phone -, *Check for updates*: installed from the computer, nothing to download;
  *Notifications of this phone*: on / off and the kinds).
  An app older than the one the computer serves is blocked by a popup until it is updated (*Install*: the
  APK of the computer, Android asks once) - checked when it opens, when it comes back in front, and live by the page
  (the same popup in the page inside the app; nothing in a browser). The same page in an app: the computer trusted once (its authority pinned after its fingerprint is
  shown: no warning), its notifications, its microphone; a newer app on the computer is offered (never an older one),
  and an app too old for this xcluster says so.
  **Its last crash** is kept on the phone (where it stopped in the code, the versions, the screen, the phone model;
  never a text of a conversation) and offered at the next start: *Send* puts it in `crashes.log` beside the app on
  the computer (`~/.local/share/xcluster/app/`) and tells the global session.
  **It finds the computer by itself** on the LAN (`[web] discovery`, on by default): its setup page lists the
  xcluster of this network whose web access is open (*Search this network*, at once when it shows: one tap
  connects; the computer trusted already marked), and when the address it knows no longer answers (the computer got
  another address), the app and its notifications find the computer trusted again at its new address before trying
  the one from outside - a broadcast on UDP 8789 answered by the core with its name, its port and the fingerprint of
  its authority (the app checks it is the one it pinned), never its code.
- **Completion** like in the terminal: `@file`, `/command`, the argument of `/cd` `/new` `/mode` `/model` `/effort`
  `/restore`, and the folder of a new session (from the home folder); ↑↓, Tab / Enter, Esc.
- **Voice** (⚙ of the page): the microphone of the browser, *tap to talk* or *hands-free* (each sentence cut by its
  silence, `[voice] end_silence`); each sentence recognized by the speech model of the settings (`listen_model`: a
  voice-listen kept loaded, ~10 s the first time) with the vocabulary; it waits `confirm_seconds` (paused while you
  speak, Send now / Cancel / Edit), the cancel / send words act on it. The answers read aloud by the voice of
  xcluster (`say_engine`, `say_voices`: a wav from voice-say) or by the voice of the device.

- **Beyond the LAN** (`[web] remote`, settings page > Web > *Beyond the LAN*), the TLS of xcluster end to end
  (its certificate names the address used from outside; the app goes there by itself when the LAN is not reached, the
  same trusted phone):
  - `tailscale` (recommended): this computer and the phone in the same tailnet (WireGuard), nothing open to the
    Internet; its address `https://<its MagicDNS name>:<port>`;
  - `router`: a port of the router opened to this computer (by UPnP when `upnpc` is installed, else told to open it),
    `remote_host` (a dynamic DNS name, else its public address), `remote_port`; open to the Internet.
  From outside, each new device waits for your approval (even with `approve = false`), 5 wrong codes block its
  address 15 minutes; plain http is refused. Not a TLS-terminating tunnel (Cloudflare...): it would read the traffic.
- Open: settings page > Web (`[web] enabled`, opened at every start), the palette *Web access: open*, `xcluster
  web on` (this run), `xcluster --web`. Its address and its code are shown at the bottom right of every
  terminal and window (an interface attached to the core too; the status / notices on its left, cut with … when too
  long), in the color of the style: `● web https://192.168.1.12:8787 · code 123 456 · 2 connected · ping 24 ms · 1
  waiting for you` (● someone connected, ○ open, nobody, ✕ the port not opened). Reached from outside (`[web]
  remote`): its public address first, `web https://pc.tailnet.ts.net:8787 (LAN 192.168.1.12:8787) · ...`; asked but
  not reached: `· outside ✕` (`xcluster web` tells why). A click copies the code (the desktop clipboard: wl-copy, xclip, xsel; the terminal's too, OSC 52: over ssh),
  *devices ›* opens their list.
- **A 6-digit code**, new at every opening, after 5 wrong ones (each wrong one answered 1 s later) and on a kick of
  every device.
- **Then your approval here** (`[web] approve`, on): the device waits, its popup shows its name (typed in its page,
  else its browser and system), its address and its browser: **Allow**, **Allow and trust** (no code nor approval
  next time), **Deny**, *Later* (the palette: *Web: allow ...*); the notification has the same buttons.
- **Several devices at once**, each one its cookies (bound to its address; 30 s without a request: gone).
- **Web devices** (*devices ›* at the top, the palette, `web devices`): the connected / waiting ones with their
  **ping** (the round trip of their page, measured every 5 s, smoothed; the mean one at the top), the trusted ones,
  the banned ones. Tick devices (Space, a click), then kick them, kick all of them (a new code; confirmed), remove
  their trust (the code asked again), **ban** them (confirmed: out, trusted no more, refused from now - their code
  too; from outside the LAN their address too) or **unban** them. Kept in `~/.config/xcluster/web/trusted.json`
  and `banned.json` (0600); the trusted and banned ones are listed and edited while the web access is closed too (the palette *Web
  devices*, `xcluster web`). `xcluster web ban <ids>` / `web unban [ids|all]` too.
- **This network only**: the browser must have a private address (10/8, 172.16/12, 192.168/16, 169.254/16) of the
  subnet of one of the interfaces of this computer (or be on this computer); the page answers only by the address or
  the name of this computer (a public name pointed at the LAN refused) and the requests of another site are refused.
- From the page: the commands of the sessions (list, read, send, allow, interrupt, spawn, close, rename, mode, model,
  tasks, trash, restore...) and the settings (its settings page); never the web access itself (its devices, its
  trust: here only).
- **HTTPS** (`[web] https`, on by default; built with OpenSSL): an authority of this computer made once in
  `~/.config/xcluster/web/` (`ca.pem`, its key 0600), and the certificate of the server signed by it, naming every
  address of this computer (made again when they change, and 30 days before its end). **No browser warning** once the
  authority is trusted by a device: this computer with `xcluster web trust-ca` (the palette: *Web access: trust
  its certificate*; the system store, read by Firefox, Chrome and curl; `web untrust-ca` undoes it), the other ones
  from the login page (*trust this computer once*: `/ca.crt` and the steps for Android, iPhone, Firefox, Windows,
  macOS). The code and the conversation are encrypted, and the microphone of the page is allowed (browsers refuse it
  on plain http). A plain `http://` request is sent to `https://`. Off: plain HTTP, no microphone.
- **The certificate fitting the way it is reached**: with *Beyond the LAN* = `tailscale`, xcluster gets the
  **real certificate of the tailnet** (`tailscale cert <computer>.<tailnet>.ts.net`, Let's Encrypt) and serves it to
  that name (SNI): **no warning on any device, nothing to install**; got apart (its own popup: Let's Encrypt takes
  seconds, a minute; the authority of this computer serves meanwhile), renewed every day without closing the port. The
  LAN address and the router keep the authority of this computer (trusted once per device: no warning, and nobody else
  can make a certificate it accepts - its key never leaves this computer). Needed once: the HTTPS certificates of the
  tailnet on (login.tailscale.com › DNS › HTTPS Certificates) and this user allowed to ask for them (*Services ›
  Outside › Allow tailscale certificates*: `tailscale set --operator=$USER` by the password window). Missing: told in
  red in the settings, its failure popup (Retry), the authority served meanwhile. Note: a public certificate is listed
  in the public Certificate Transparency logs - the name of the computer in its tailnet is public, nothing else
  (reaching it still needs the tailnet). *Services › Web access* tells the certificate served and its fingerprint.
- A firewall may have to let the port in (`[web] port`, 8787: `firewall-cmd --add-port=8787/tcp`; the Fedora
  Workstation zone already lets 1025-65535 in), and UDP 8789 for the app to find the computer
  (`firewall-cmd --add-port=8789/udp`).

## Terminal mode

The terminal interface of xcluster itself (`xcluster --tty`: its panels, its keys, its mouse, its popups)
can run in the browser and in the window, as if you sat at the terminal of the computer.

- **In the browser** (a device has the keyboard of the page, not the computer: with `[web] shell` off nothing of the computer starts from it, no editor by `Ctrl+E`, no viewer, no file manager; its clipboard is its own; the code, the approvals and the bans stay on the computer): the web access serves a *terminal page* on its own port, `[web] tty_port` (2222 by default; 0:
  off; outside: `tty_remote_port`, 0: the same port), with the same code and approval as the page; the ⌨ button of the
  page opens it. A real `xcluster --tty` runs in a pty on the computer for each connected device (kept while the
  page reads it, closed 2 minutes after the page is gone, 8 at once at most). One encrypted WebSocket (`wss://`, the
  same port and cookie) carries every key and the screen: the computer keeps the screen (its own terminal emulator) and
  sends only the rows changed, at once when the terminal ends a frame (about 10x fewer bytes than its raw output, a key
  echoed in about one network round trip instead of several), the page draws only those rows; its bar shows `live ·
  ping … ms · … fps`. Without a WebSocket (a plain http build, a proxy that drops it) it falls back to polling. The
  socket is checked like the page: the device connected (its cookie, its address; kicked, logged out or banned: closed
  at once), the Origin of this page only (no other site may open it), never the app, masked frames of 1 MB at most, 4
  per device, closed after 30 s of silence. **⛶ fullscreen** locks the
  keyboard (Chrome / Edge): Ctrl+T, Ctrl+N, Ctrl+W... reach the terminal instead of the browser (F11 or Esc held
  leaves); elsewhere use the Alt doubles (Alt+N, Alt+P). The rules of the page apply inside it: the shell (`!`) only
  with *Shell from the page*, the settings sections of *Settings from the page* only, the services with `services`, no
  key (`/login`), nothing installed; the app never gets it (a browser only: its own page is for the phone).
- **In the window**: `xcluster -g --tty-mode` (or `[ui] gui_mode = tty` to keep it) shows the terminal interface
  inside the window (a pty of this computer, the window stays the core of the sessions): every key of a terminal,
  the mouse, resized with it; the terminal quit (Ctrl+Q) closes the window.
