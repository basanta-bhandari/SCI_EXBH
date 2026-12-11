# LEARN_AI · Tutor

An AI tutor that does more than answer questions. It checks what you already
understand, maps the ideas you need to reach your goal, teaches one reasoning
step at a time, and keeps a **knowledge graph** of what you've learned across
sessions. [Why it's not just a chatbot →](docs/booth/why-not-a-chatbot.md)

## Run

```sh
./start.sh            # → http://localhost:3000
./start.sh --rebuild  # after pulling new code
```

The first run needs internet and takes a few minutes (`npm ci` + build).
After that it starts in seconds. Needs **Node.js 22+** (`sudo pacman -S nodejs npm`).

## First-time setup (in the app)

1. **Settings → Providers** → paste an API key:
   - **Google** = Gemini key
   - **OpenRouter** key
   - **Hack Club AI** (or any OpenAI-compatible server): **+ Add a provider → Custom endpoint**,
     enter the full base URL *including* `/v1`, choose *API key*, paste the key.
2. **Settings → Agent** → pick the **Strong**, **Cheap** and **Vision** models.
   Nothing runs until these are set.
3. Close Settings, type a topic in the input box, and choose **Teach** or **Practice**.

Keys are stored only on this machine in `data/` (git-ignored). Never in the
repo, never sent to the browser. **After the exhibition, delete `data/`** to wipe the keys and sessions.

## Show at the booth

- **Plan**: start a Teach session, answer the opening questions, then click the plan chip to see the dependency map.
- **Teaching**: accept the plan. Each step pairs an explanation with a check.
- **Knowledge graph**: Home in the sidebar shows the graph of everything learned.

## Credits

Tutor is a modified fork of **[LearnHarness](https://github.com/amosblomqvist/learnharness)**
by Amos Blomqvist ([learnharness.ai](https://learnharness.ai)), licensed under the
**GNU AGPL-3.0** (see [`LICENSE`](LICENSE)). The modified source is this folder:
<https://github.com/basanta-bhandari/SCI_EXBH/tree/main/LEARN_AI>.
The upstream README is kept at [`docs/UPSTREAM-README.md`](docs/UPSTREAM-README.md).
Fonts: JetBrains Mono and Source Sans 3 (SIL OFL, `app/fonts/OFL.txt`).
