+++
title = "Voice control"
summary = "Talk to your sessions: listening modes, confirmation, target, words, vocabulary, engines and the wake phrase."
section = "guide"
order = 50
keywords = "voice microphone push to talk wake word ok claude speech listen say piper kokoro whisper parakeet engines vocabulary"
+++

The voice is optional and local by default: `[voice] enabled = true`. It uses the tools `voice-listen` (speech to text, sherpa-onnx) and `voice-say` (text to speech, Piper); the palette action *Voice: what is missing* lists what to set up (tools, enrolment, voices, models, API keys).

## Listening modes {#modes}

| Mode (`[voice] mode`) | Listening | Prompt |
|---|---|---|
| `push` | push-to-talk: `F5` starts, `F5` again stops | every sentence heard while listening |
| `auto` | always; `F5` pauses / resumes | every sentence heard |
| `wake` | always | only after the wake phrase (`wake_word = "ok claude"`): *ok claude, list the sessions* sends it; the phrase alone arms the listening for `wake_seconds` |

`--voice auto|wake|push` sets it for one run. The speech model loads at start (about 10 s). In `push` mode it loads at the first `F5`, and 20 s after `F5` closes the listening stops and the microphone is released: the next `F5` loads it again. `only_me = true` accepts only your enrolled voice (`voice-enroll`).

## Confirmation {#confirm}

What is heard shows live in the voice bar, then waits `confirm_seconds` (3) with its target and a countdown, with the buttons **Send now**, **Drop**, **Correct** (or Enter, Esc, Ctrl+C). A sentence with no letter nor digit (`. ...`, the noise of a muted microphone) is ignored: never shown, never sent.

## Where it goes {#target}

A transcription goes to the session on screen **when it is sent** (send word, key or end of the delay), not when you started to speak: switch session while it waits and its target follows, shown live. Several interfaces open (terminal, window, web page, phone): the one you used last. None open or none in front (wake phrase from elsewhere): the global session.

A session named in the sentence wins and never changes: `<session>: ...` (exact name or id) or `session <name> ...`. With `[voice] target = "global"` (settings *Voice > Transcription goes to*) everything else goes to the global session. The global session receives the text marked `[voice]`, asks again when a word looks misheard or the request is ambiguous, and only its answers are read aloud.

## Send and cancel words {#words}

Say a **send word** (*envoie*, *valide*, *go*, *send*) or a **cancel word** (*annule*, *stop*, *cancel*) alone while a transcription waits and it acts at once. Case, accents, punctuation, hyphens and spaces do not count (*vas y*, *vas-y*, *vasy*). A word close enough is taken too:

| Accepted | Example |
|---|---|
| the same French sound | *envoi*, *envoyez*, *on voit*, *en voie* for *envoie*; *a nul*, *annulez* for *annule* |
| words of 4 to 7 letters | 1 letter wrong, missing, added or swapped |
| words of 8 letters and more | 2 of them |
| words of 3 letters and less | exact only |

The notice tells what was taken (`heard "on voit": send`). The closest word wins; as close to a send word as to a cancel word, it is neither and stays text. A few common words one letter away (*step*, *shop*, *annuel*, *envie*, *sens*, *sent*, *valise*, *vase*, *abord*, *cancer*) are never taken unless you list them. A word inside a longer sentence never acts. With nothing waiting, only the exact words act. The words are in `voice-words.txt` of the config folder (settings *Voice > Voice words*), one per line under `[cancel]` and `[send]`.

## Muted microphone {#muted}

`F5` with the default microphone muted or at volume 0 shows an error in the session on screen with the command that fixes it, and the voice bar keeps the warning while it stays so (also when muted during the listening). It is read with `wpctl`, else `pactl`; without both, no check. xcluster never unmutes by itself.

## Vocabulary {#vocabulary}

Proper names that recognition bends are written back before the sentence is shown: `vocabulary.txt` (settings *Voice > Vocabulary*) maps a name to the ways it is heard (`libutils = lib utils, lib you tils`). The names of your sessions, the projects of the map of your computer and your own names are added by themselves.

## Answers aloud {#speech}

The global session's answers are spoken as a short summary in their language (`speak`, `summary_chars`). `F6` or `Ctrl+C` (an empty prompt) stops it. `say_engine` picks the engine (local `piper`, `kokoro`, or the free-tier `elevenlabs` / `cartesia`; a failing engine falls back to Piper) and `say_voices` the voice per language.

## Engines {#engines}

`listen_model` chooses the recogniser: local `parakeet` (French, English, mixed), `whisper` (99 languages, slower), `kroko-fr` (French only, live, fastest), or the free-tier APIs `groq` and `deepgram` (a key stored by `xcluster auth login groq`). `xcluster engines` lists each engine with its limits, free use and whether it is ready.

## The web page and the phone {#web}

The web page uses the microphone of the browser (https is required): *tap to talk* or *hands-free*, each sentence recognised by the speech model of the computer. See [Interfaces](page:interfaces).

## Wake phrase while closed {#service}

`xcluster service enable` installs a user systemd unit whose light detector hears the wake phrase and opens xcluster with the voice on. Nothing heard is kept: the audio goes through a ring of 0.5 s that is overwritten in place. See [Settings](page:settings#service).
