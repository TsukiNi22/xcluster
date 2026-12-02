# Background service

**Background state.** A session whose turn is over but whose shells, tasks or agents still run in the background is
purple, `~_~ background` (terminal, window, page); it turns grey (idle) only once all of them ended. **F7 / Alt+B** opens
what it runs: each agent (foreground or background) and shell with its time going on live, a running shell's last lines as they come. `/shells` adds
them under the `!commands`, `/jobs` lists the running ones of every session, `/kill <id>` stops one. One that ends or is killed is a line of the
conversation, its last output kept in its log, and wakes the session: the answer goes back to whoever follows it (`[reply from ...]`); an agent gone with its
background: `[stopped: ...]` names what stopped. A sub-session can tell something before the end of its turn: `report_status`, `[status from ...]`.

**Locked or asleep.** A locked screen never stops xcluster (nor its agents): only a *suspend* does. `[service] keep_awake`
(*Keep the computer awake*) keeps the computer from suspending by itself (idle) with a `systemd-inhibit` that xcluster renews
every 100 s: `off` - never; `working` (default) - while a session works on a turn; `always` - while xcluster runs. The lid and the
suspend menu still work (idle suspend only); the inhibitor ends by itself, even if xcluster dies.

`xcluster service enable` installs and starts a systemd user unit (`~/.config/systemd/user/xcluster.service`,
started with the graphical session): saying the wake phrase (`[service] wake_word`, else `[voice] wake_word`: "ok
claude") opens xcluster with its voice on at once (`--voice auto`, `[service] voice_mode`): `[service] frontend =
"auto"` (default) opens its window when it can (built with Qt6, a display), else - or when the window fails to start -
a terminal (the first installed or `[service] terminal`); `"gui"` the window then a terminal on its failure; `"tty"` a
terminal only. Every try and its failure is in the journal (`service logs`); all of them failed: `FAILED to open`.
(The terminal that has the focus can't be used: GNOME on Wayland tells no one which window it is.)

| Command | Effect |
|---|---|
| `service setup [--debug]` | write the unit and the detector (`~/.local/share/xcluster/wake.py`); `--debug`: the unit runs `service run --debug` (setup again without it to stop) |
| `service enable [--debug]` / `disable` | set up and start now (a running one restarted on the new unit) and at every session / stop and not at the next one |
| `service start` / `stop` / `restart` | now only |
| `service status` | installed, active, enabled, DEBUG when it is, an instance running |
| `service logs [--follow]` | its journal (`journalctl --user -u xcluster.service`): start, detector, launches and their failures |
| `service remove` | stop, delete the unit and the detector |
| `service run [--verbose] [--debug]` | the loop the unit runs (`--verbose`: the end of the text of every sound; `--debug`: the whole text heard, the levels and the wake events - for the tests only) |

The journal always tells what the service does: its start (wake phrase, front-end, voice), the detector started /
ended by itself (its exit code) and the next try, the detector paused while an instance runs, every wake with the
exact command run, then `xcluster started (N ms)`, `failed at its start` with the last lines of its unit
(`xcluster-app-<time>-<n>.service`: `journalctl --user -u <unit>`) or `did not answer on its control socket
in 20 s`. Nothing heard is written there out of `--debug`.

- **Light**: the microphone is read all the time, but the speech recognition (the French model of `voice-listen`,
  one thread) only runs on the sounds louder than the background: ~2 % of one core in a quiet room (`voice-listen`
  itself: ~300 %), ~180 MB for the model kept loaded (so the phrase is caught at once).
- The agents run in a session of their own (`setsid`): the signals of the terminal (its tab closed) never reach them,
  xcluster stops them itself.
- **One xcluster**: while an instance runs (opened by the service or by hand) the detector is stopped (no
  microphone, no CPU); it starts again when the instance quits. The instance is started outside the unit
  (`systemd-run --user`): stopping the service doesn't close it.
- **Privacy**: nothing heard is kept longer than needed: the audio goes through one read buffer and a ring of 0.5 s,
  written over in place and zeroed; the recognition sees at most 3 s at a time; of its text only the last characters
  that can hold the phrase are compared (its length + 10); only the wake event leaves the detector, its buffer zeroed.
- `--voice auto|wake|push` also works by hand: the voice on for this run, whatever the config says.
