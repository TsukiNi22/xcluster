# Voice

`[voice] enabled = true`, then one of three listening modes:

| Mode | Listening | Prompt |
|---|---|---|
| `push` | push-to-talk key (F5: start, F5 again: stop; a sentence ending just after is kept) | every sentence heard while listening |
| `auto` | always, from the start (no key; F5 pauses / resumes) | every sentence heard |
| `wake` | always | only after the wake phrase (`wake_word = "ok claude"`, variants separated by commas): "ok claude, list the sessions" sends it; "ok claude" alone arms the listening `wake_seconds` (optional spoken `wake_reply`) and the next sentence is the prompt |

- The speech model is loaded at the start (about 10 s, `… loading the speech model` in the status line), in every
  mode: F5 listens at once.
- The sentences of one utterance are one prompt (push mode: everything said until F5 closes; auto / wake modes: the
  sentences heard before the confirmation ends). `<session>: ...` goes to that session only for its exact id / name.
- `only_me = true`: only the enrolled voice of the user (`voice-enroll`).
- The prompts of the voice reach the global session marked `[voice]` (its system prompt asks again when a word looks
  misheard); the mark is not shown in the transcript nor kept in the history.
- What is heard shows live in the voice bar (🎙, in italic), then the sentence waits `confirm_seconds` with its target
  and its countdown, and its buttons **✓ Send now / ✗ Drop / ✎ Correct** (the terminal and the window, every interface
  of the core); also Enter on an empty prompt (send), Escape (drop the last one), Ctrl+C (drop them all), the palette,
  or the send / cancel words said alone. The global session gets it as `[voice] ...` and asks when a word looks wrong
  or the request is ambiguous.
- `session <name> <text>` (or `<name>: <text>`) goes straight to that session.
- **Speech model** (`[voice] listen_model`, settings page > Voice; empty: the choice of `voice-models use`):
  `parakeet` (NVIDIA Parakeet TDT 0.6B v3, int8, 640 MB: French, English and both mixed, the text live while speaking -
  the piece being said decoded again every second or so -, the sentence final ~1 s after its end), `whisper` (Whisper
  small int8, 360 MB: slower, 3-6 s, its live text every 3 s or more), `kroko-fr` (the
  French streaming model: live text, the fastest, French only), or the free-tier APIs `groq` / `deepgram` (below).
  `voice-models list | use <m> | install <m>`; changed in the settings, voice-listen starts again on it.
- **Engines** (free or free-tier only; the settings page > Voice shows, for the value chosen with ←→, what it handles,
  its strengths and limits against the others, its free use, its voices and its links; `xcluster engines`, MCP
  tool `voice_engines`):

  | Engine | Kind | Where | Languages | Strengths | Limits | Free |
  |---|---|---|---|---|---|---|
  | `parakeet` | speech to text | local | 25 European | best local accuracy, French / English mixed, live text | ~1 s after a sentence, 640 MB | unlimited |
  | `whisper` | speech to text | local | 99 | widest coverage offline | 3-6 s a sentence | unlimited |
  | `kroko-fr` | speech to text | local | French | streaming, fastest, 68 MB | French only | unlimited |
  | `groq` | speech to text | API | 99 | Whisper large-v3-turbo: best accuracy, ~0.5 s | audio sent, no live text | 8 h of audio a day |
  | `deepgram` | speech to text | API | 40+, `multi` mixes 10 | language switched inside a sentence | audio sent, no live text | $200 of credit once |
  | `piper` | text to speech | local | ~40 | instant, light; the fallback of the others | synthetic voices | unlimited |
  | `kokoro` | text to speech | local | 8 (fr: 1 voice) | natural, read sentence by sentence | ~1 s a sentence on CPU, ~600 MB loaded | unlimited |
  | `elevenlabs` | text to speech | API | 32 | very natural, largest voice library | text sent, small quota, non-commercial | ~20k characters a month |
  | `cartesia` | text to speech | API | 42 | fastest (~0.2 s), speed / emotion controls | text sent, credits once, non-commercial | 20k characters once |

  `[voice] listen_model` picks the speech to text, `listen_language` the language spoken (whisper and the APIs; empty:
  found by the model), `say_engine` the text to speech and `say_voices` its voice per language (`fr=ff_siwis,
  en=bf_emma`; `es=kokoro:ef_dora` another engine for a language; missing: the engine's default for it). The language
  of an answer is found from its words (French, English, Spanish, Italian, German, Portuguese, Dutch). The APIs: their
  key by `xcluster auth login <groq|deepgram|elevenlabs|cartesia>` (read by voice-listen / voice-tts from the
  keyring or credentials.json, never on a command line, or `$GROQ_API_KEY`...); a failing API (no key, network, quota):
  the sentence recognized by the local model, the answer read by Piper (`voice_fr` / `voice_en`). Kokoro:
  `voice-models install kokoro`; its server (`voice-tts --serve`) keeps the model loaded and ends after 15 min unused.
- **Sentences** (parakeet / whisper): from 0.6 s before the speech is detected (its soft first syllable kept) to
  `[voice] end_silence` of silence after the last voice (default 1.0 s: a short pause, two sentences said in a row are
  one sentence; the cut just after the last voice, never in a word), recognized piece by piece between its pauses (each
  piece its own language: French and English mixed), a speech longer than 30 s cut at a pause. While the user speaks
  ("…", and 2 s after for the end of the sentence) the countdown of a transcription waiting is paused ("paused while you
  speak"), then full again once the new text is added - or sent / dropped at once by a send / cancel word.
- **Said alone while a transcription waits** (compared without case, accent nor punctuation, no wake phrase needed):
  a cancel word ("annule", "stop", "laisse tomber", "cancel"...) drops it, a send word ("envoie", "valide", "vas-y",
  "go", "send"...) sends it at once; nothing waiting, a cancel word stops the answer being read and the turn of the
  global session (only heard while it speaks with `voice-listen --duplex`). The words: `voice-words.txt` of the config
  folder, edited in the editor (settings page > Voice > *Voice words (edit)*, palette *Voice words*), one per line under
  `[cancel]` / `[send]` (`[voice] cancel_words` / `send_words` add more).
- Ctrl+C (an empty prompt) or Esc stop the reading (an answer read after its turn too, the turn interrupted when it runs); the reading
  stops with xcluster (voice-say and its piper | pacat in a group of their own).
- **Vocabulary**: the proper names the recognition bends are written back in every sentence heard, before it is shown,
  routed and sent: the file `vocabulary.txt` of the config folder (`[voice] vocabulary`; settings page > Voice >
  *Vocabulary (edit)*, palette *Vocabulary of the voice*), one name per line with the ways it is heard
  (`libutils = lib utils, lib you tils`), plus by themselves the names of the sessions, the projects of the map of this
  computer and your names (`[user] nickname`, the login). A long name (7+ letters) is also found one or two letters off;
  a common word is never replaced.
- Answers of the global session are spoken as a short summary, in their language (`say_engine`, `say_voices`; Piper:
  `voice_fr`, `voice_en`); F6 stops.
- The palette action **Voice: what is missing** lists what to set up (tools, enrollment, voices, English speech model,
  the model or the API key of the engines chosen).
