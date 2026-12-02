# Updates

A newer xcluster installed over the running one (`setup.sh`, a package: the binary on disk replaced, its version
higher; a rebuild of the same version or an older one: nothing) is seen by the core within seconds and offered in
every terminal and window: **Update** (the default: Enter / `u`), **Ignore** this version (offered again for a newer
one), **Quit** (everything stopped, to start again by hand), Esc later (the palette: *Update xcluster*). Update:
a progress popup - the turns running end first (their sessions named), and their background too: each background shell /
agent / job is labelled at its start, **safe** or **dangerous** (a push, a deploy, a removal, root, a migration, a publish...: a tag
in the agents and jobs lists); one started less than a minute ago and labelled safe is stopped and run again after the update (its
session told by the new version), every other one is waited for - then the sessions saved, then the core runs the new
binary in its own place (same pid: a systemd service keeps running, same arguments, the sessions resumed at once), its
terminals and windows follow it by themselves (an *Updating xcluster…* popup while it starts, then each one runs
the new binary too, same pid, same terminal) and the web pages reload; the conversations go on (`--resume`), a notice
says `updated: 1.4.17 -> 1.4.18`. Never from the web page or the global session (the user only). Ignored, or missed: **`/update`**
updates now (an ignored version too), `/update check` brings its popup back, and **Settings > Services > Update** shows the version
running and the one installed (offered or ignored) with *Update now*, *Offer it again* and *Check again* (the binary on disk read again).
