+++
title = "Image generation"
summary = "The sessions make images through image_generate: OpenAI, Google Imagen / Gemini, xAI, Stability, Replicate, fal, Black Forest Labs, a local ComfyUI or Ollama; off by default, asked to you each time."
section = "concepts"
order = 36
keywords = "images image generation image_generate openai gpt-image-2.6-flare google gemini imagen xai grok stability replicate fal flux bfl comfyui ollama local workflow max_per_day ask mockup icon illustration"
+++

## The idea {#idea}

A session that needs a mockup, an icon or an illustration asks it with the MCP tool `image_generate` (a sub-session of any agent, a sub-global or the global session). xcluster runs the provider of **Settings > Images** (`[images]`, protected: the global session never changes it) and writes the image to a file. It is **off by default**, and each image is **asked to you first** unless you turn that off.

## Settings {#settings}

| Setting | What it does |
|---|---|
| `enabled` (`false`) | on: `image_generate` works and is among the tools of the sub-sessions (at their next start) |
| `provider` (`openai`) | the provider used when the session names none (below) |
| `model` (empty) | empty: the default of the provider |
| `size` (`1024x1024`) | `WIDTHxHEIGHT`; the providers that take an aspect ratio get the closest one |
| `ask` (`true`) | each image asked to you (Allow / Deny) with its prompt; `false`: made at once (a confirmation first) |
| `max_per_day` (`20`) | images a day, every session together, the ones made only; `0`: no limit |
| `dir` (empty) | where an image goes when the session names no file; empty: `~/.local/share/xcluster/images` |
| `url` (empty) | the server of the provider; empty: its own |
| `workflow` (empty) | ComfyUI: a workflow of yours exported in the API format |
| `timeout` (`180`) | seconds for one image |

## Providers {#providers}

| Provider | Default model | Key |
|---|---|---|
| `openai` | `gpt-image-2.6-flare` (`gpt-image-2.6-sunburst` too) | the one of the `openai` provider; none with a `url` of your own (LocalAI, a proxy) |
| `google` | `gemini-3.1-flash-image`; an `imagen*` model answers through Imagen | `xcluster auth login google` (an AI Studio key) |
| `xai` | `grok-imagine-image-2.0` | `xcluster auth login xai` |
| `stability` | `core` (`ultra`, `sd3*` too) | `xcluster auth login stability` |
| `replicate` | `black-forest-labs/flux-schnell`, any `owner/model` | `xcluster auth login replicate` |
| `fal` | `fal-ai/flux/schnell`, any fal model | `xcluster auth login fal` |
| `bfl` | `flux-pro-1.1` (Black Forest Labs) | `xcluster auth login bfl` |
| `comfyui` | the first checkpoint of the server; `model` a checkpoint name | none: local, `http://127.0.0.1:8188` |
| `ollama` | `x/z-image-turbo` (an image model of Ollama, experimental there) | none: local, `http://localhost:11434` |

- The keys are stored like the others (the keyring, else `credentials.json`): `xcluster auth list` shows them; they are not agent backends.
- ComfyUI: without `workflow`, a plain text-to-image graph (the checkpoint, the prompt, the size, 20 steps); with one, `%prompt%`, `%width%`, `%height%` and `%seed%` are replaced in it, and the first image of its output is taken.

## The tool {#tool}

`image_generate` takes `prompt` (required, 4000 characters at most), `provider`, `model`, `size`, `out` and `view`.

- `ask` on: the answer is `{asked}` at once; you get a popup with the prompt beside Allow / Deny; on Allow the image is made and its path comes back to the session as a `[reply]` message, on Deny it is told nothing was made.
- `ask` off: the image is made during the call and the answer carries `path`, `provider`, `model`, `bytes`, `mime` and the `note` of the provider (its revised prompt); `view: true` adds the image itself so the agent sees it.
- `out`: a file in the folder of the session (relative or absolute), its extension following the image (`.png`, `.jpg`, `.webp`); anywhere else, a hidden folder or `..` out of it: refused. Without `out`: the folder of the images, named after the date and the prompt.
- Every image, made or failed, is written down in `images/log.jsonl` of the data folder (its session, provider, model, prompt, path): `max_per_day` counts it.

## Security {#security}

- The key goes to the script in its environment, never on a command line nor in a file; the script (`image-generate.py` of the data folder, written by xcluster) uses the Python standard library only.
- The whole `[images]` section is protected: a session can neither turn it on, nor stop the questions, nor point `url` or `workflow` elsewhere.
- Each image may cost on the account of the provider: keep `ask` on, or a low `max_per_day`.

Test: `tests/desktop/images.py`.
