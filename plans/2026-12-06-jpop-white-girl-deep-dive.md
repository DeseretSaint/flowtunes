# J-Pop, tuned to White Girl — the deep dive

Date: 2026-12-06 · Branch: `jpop` · Machine: deseretsaint (RX 9070 XT, 60 GiB RAM)

Keaton's ask: Flowtunes had a J-Pop genre that was "the general style, good enough
we can build it." He wanted it to sound like the channel **White Girl** — lyrically
and musically — polished and professional, not generic. Three reference links:

1. https://youtu.be/ydAf42cyC8Q — 【playlist】Chill playlist "High Five"
2. https://youtu.be/IUARG6yQKvE — Chill playlist "Skip" (winter)
3. https://youtu.be/6CQWklzrUZQ — Chill playlist "Mysterious"

Plus the channel's one single-song upload, 砂の記憶 Memory of Sand (qXSgqd-bLr0),
as a fourth sample.

## The channel

White Girl (ホワイトガール), 109K subscribers. Self-described: chill J-POP,
Japanese Song, R&B "made by a girl living in Japan" — stylish, emotional
room-listening songs, sleep/work/study BGM, 夜に聴きたい曲. The description
discloses AI-assisted production per YouTube's guidelines, so the catalog is
directly comparable to what ACE-Step 1.5 renders on this machine. 405 uploads,
nearly all one-hour playlists. X: @WhiteGirlJapan · BOOTH: whitegirl.booth.pm ·
Apple Music artist 1775579422 · Spotify artist 6A2s8366JzZQ1FuNwxgxgj.

Playlists sampled (tracklists from the video descriptions):

**【playlist】Chill playlist "High Five" - チル＆クールなリズムで魅了するJapanese songs Playlist🚬**
(2026-04-06, 1:02:29, 437,653 views) — chill & cool rhythms:
High Five, Bitter Cigarette, Night Walker, Daydream, Strawberry Moon, One Wish,
Pinky, Gray Smoke, After School, Ghost Pixel, My Polaris.

**【playlist】Chill playlist "Skip" - チル＆中毒的で絶対好きになるJapanese songs Playlist😈** —
chill & addictive, "you'll definitely fall in love": winter, ski-chant energy:
Skip, Hold Me Tight, Absolute Winter, A Palm-Sized Miracle, Orion, Typing,
pm 7:00, Winter Is Coming, Red Scarf, Sweet Cocoa.

**[playlist] Chill Japanese songs - 怪しい雰囲気漂うミステリアスなJapanese songs playlist🎧**
(2025-03-02, 1:04:19, ~1.8M views) — a mysterious atmosphere, dark candy, neon night:
Dark Candy, Uneven Love, Untouchable Love, Wonderland, Swaying and Swaying,
If the Night Continues, Our Rhythm, Light Like a Smile, Gentle Night Breeze,
Tears of Rain, Swimming Night.

Single: **砂の記憶 Memory of Sand** (qXSgqd-bLr0, 3:23) — the channel's one
non-playlist upload.

## What was measured

Method: yt-dlp metadata + auto-transcripts for all three playlists; the audio of
each downloaded and cut into 22 track segments at the description timestamps
(ffmpeg, 22 kHz mono); librosa 1.0.1 (uv venv, Python 3.12) for tempo, chroma
key estimation (Krumhansl-Schmuckler), RMS loudness and spectral centroid.
Raw results: `~/.hermes/cache/scratch/wg/analysis.json`.

| Track | BPM | Key (conf) | RMS dB | Centroid Hz |
|---|---|---|---|---|
| High Five | 112.3 | G# minor (0.97) | -16.1 | 2936 |
| Bitter Cigarette | 92.3 | A minor (0.97) | -16.5 | 3127 |
| Night Walker | 117.5 | F# minor (0.98) | -16.3 | 2998 |
| Strawberry Moon | 112.3 | C minor (0.98) | -15.1 | 2045 |
| Pinky | 89.1 | G# minor (0.98) | -15.9 | 2667 |
| Ghost Pixel | 99.4 | A# minor (0.98) | -15.1 | 2788 |
| My Polaris | 136.0 | F minor (0.97) | -15.1 | 3307 |
| Skip | 89.1 | F# minor (0.98) | -16.6 | 2659 |
| Hold Me Tight | 103.4 | D# minor (0.98) | -17.3 | 3135 |
| A Palm-Sized Miracle | 95.7 | **D major** (0.99) | -17.9 | 2523 |
| Orion | 117.5 | G# minor (0.97) | -16.4 | 2999 |
| Typing | 117.5 | F# minor (0.98) | -17.4 | 2894 |
| Red Scarf | 89.1 | A# minor (0.98) | -16.2 | 2935 |
| Sweet Cocoa | 103.4 | C# minor (0.98) | -16.0 | 3688 |
| Dark Candy | 95.7 | D minor (0.98) | -14.8 | 1851 |
| Uneven Love | 99.4 | G# minor (0.99) | -16.4 | 1736 |
| Untouchable Love | 129.2 | E minor (0.98) | -13.5 | 1686 |
| Wonderland | 123.0 | F minor (0.99) | -16.2 | 2116 |
| Swaying and Swaying | 172.3 | B minor (0.99) | -15.9 | 1676 |
| Our Rhythm | 92.3 | B minor (0.98) | -15.8 | 1800 |
| Tears of Rain | 89.1 | A minor (0.97) | -15.1 | 2110 |
| Memory of Sand | 152.0 | E minor (0.98) | -17.9 | 1778 |

Findings:

- **Tempo**: 17 of 22 sit in 89-118 BPM (per-playlist medians 112 / 103 / 99).
  The five outliers (123-172) read as half-time feels (~62-86 BPM felt).
  The core band is **mid-tempo ~95-105**, not the slow ballad tempo.
- **Key**: **21 of 22 are minor** (the exception: A Palm-Sized Miracle, D major).
  G# minor ×4, F# minor ×3, then A/A#/B/C#-D-E-F minor spread. Key confidence
  0.97-0.99. This is minor-key night R&B, not bright major-key city pop.
- **Loudness**: RMS -13.5 to -17.9 dB, clustered -14.8 to -17.4 — consistently
  polished, near-commercial masters.
- **Brightness**: Mysterious is the dark end (centroid 1.7-2.1 kHz), High Five
  and Skip brighter (2.5-3.7 kHz).

## The lyrical signature

From the full auto-transcripts of all three playlists:

- **Bilingual catchphrase hooks.** The hook and usually the title is a short
  English phrase repeated through Japanese lines: "just high five", "night
  walker", "my polaris", "ski ski skip", "red scarf", "candle light", "midnight".
- **Chant repetition.** "laugh laugh laugh, nonstop nonstop fun", "jump jump
  jump", "fly fly fly, high high high", "shake it up, shake it up", "round and
  round", "sway and sway", "red scarf, red scarf". Two-to-four-word hooks that
  answer each other; call-and-response ("Are you ready for the beat?").
- **Concrete image worlds, one per song.** Cigarette smoke and lighters
  (Bitter Cigarette, Gray Smoke), neon night towns (Dark Candy, Uneven Love),
  candlelight and champagne (Hold Me Tight), a red scarf and winter air (Red
  Scarf), snow globes and constellations (A Palm-Sized Miracle, Orion),
  phone screens and notifications (Typing, Ghost Pixel), an empty classroom at
  dusk (After School, Pinky), rain and tears (Tears of Rain, Light Like a Smile).
- **One "kimi".** Second-person singular throughout; intimate, never plural.
- **The bittersweet register.** 甘くて苦い — "sweet and bitter" — recurs across
  Bitter Cigarette, Dark Candy and Gray Smoke; cool melancholy, not heartbreak.
- **Short singable lines** ending on open vowels, with soft "ooh/ah" harmonies
  under choruses and English ad-libs scattered through.
- **Structure**: ad-libbed intro, verse, pre-chorus lift, chorus carrying the
  English catchphrase, verse two, chorus, bridge, final chorus. Songs run
  2:15-3:30.
- **Titles**: one to three words, usually the English catchphrase itself.

## The gap, measured

What Flowtunes was producing in `~/Music/J-Pop` (43 tunes, Nov 28 - Dec 2, from
the sidecar recipes):

- **81-88 BPM** — slower than every core-band reference.
- **4 of 8 sampled in major** (C, G, B♭, B♭) against a 21/22 minor catalog.
- Titles like "Haaaah", "Ooh ooh ooh", "Da-da-da" — vocalizing hooks.
- Lyrics full of sakura, streetwalks and generic warm-night words; ACE-Step's
  built-in LM rewriting the caption into its own neo-soul boilerplate.

Three root causes, all real:

1. **The captions steered wrong.** "bright piano and clean electric guitar...
   soft live drums" pulls toward major-key city-pop ballads at ~85 BPM.
2. **The lyricist lane was dead.** `flowtunes.conf` had no `llm/url`, so the
   lyricist defaulted to `127.0.0.1:11436` — nothing listens there. Every sung
   tune fell back to ACE-Step's built-in 4B LM, which writes filler vocalizing
   and rewrites the caption itself.
3. **The lyricist prompt was genre-blind.** One generic system prompt for all
   13 genres; nothing told it to write like a chill J-pop R&B playlist.

## What changed

- `src/genres.cpp` — the jpop entry retuned to the measured sound: minor-key
  night-city R&B, mid-tempo 95-105 BPM, Rhodes, plucked bass, muted guitar,
  crisp snap drums, night pads, layered harmonies; turns/moods/things rebuilt
  from the reference vocabulary (Rhodes, vocal chops, neon pads, Polaris,
  Nightfall, Neon...).
- `src/genres.h/.cpp` — new `brief` field on Genre + `Genres::brief(id)`:
  songwriting notes a genre's lyricist follows. J-Pop is the first (and only)
  genre with one: bilingual hooks, chant repetition, one image world, one
  kimi, short open-vowel lines, one small story, the full structure.
- `src/lyricist.h/.cpp` — `compose()` takes an optional `brief`, inserted
  between the task and the output format; every chat request now carries
  `reasoning_effort: "low"` because qwen4-35b is a reasoning model that
  spends three quarters of the token ceiling thinking before it writes;
  `max_tokens` 1600→6400 (compose) and 300→1600 (translate);
  `composeTimeoutMs` 15000→180000 and `translateTimeoutMs` 8000→60000 to match.
- `src/flow.cpp` — `Flow::compose()` passes `Genres::brief(m_genre)`.
- `src/models.h/.cpp` — the card handoff: every `Models::start()` and
  `makeRoom()` first asks the text model holding the GPU to unload (see
  "The card handoff" below), then runs the engine command.
- `~/.config/flowtunes/flowtunes.conf` — `[llm] url=http://127.0.0.1:8080/v1`:
  the lyricist now runs on qwen4-35b-a3b, already resident on this machine,
  loopback, no key, no new downloads.
- Tests: `theJapaneseGenreCarriesItsOwnSongwritingBrief` (flowtunes_tests),
  `aGenreBriefSteersTheLyricist` + `aGenreWithoutABriefKeepsTheGenericPrompt`
  (unit_lyricist), and the three handoff tests below with a `FakeStrata`
  stand-in (flowtunes_tests).

## Verification

- Build: `./bin/build` — green.
- `unit_lyricist`: 42 passed, 0 failed.
- `flowtunes_tests`: 70 passed, 0 failed (78.7 s), including the three
  handoff tests. The `aFileWithNoSoundInItIsPassedOver` teardown flake
  passed this run.
- Install: `cmake --install build --prefix ~/.local` + desktop Exec re-pin
  (`Exec=flowtunes` resolves to the packaged `/usr/bin/flowtunes` in this
  shell's PATH, so the installed desktop file pins the fork's absolute path).
- Lyricist probe (the shipped brief sliced out of `genres.cpp`, posted to
  :8080): head-to-head at cap 6400 — uncapped `finish=length` with 0 sung
  lines (143.8 s, 4817 reasoning tokens); `enable_thinking:false` hung past
  150 s; **`reasoning_effort:"low"` won: 91.4 s, `stop`, 3169 completion /
  2253 reasoning, 48 sung lines, "Still Typing"** (`wg/probed-song.json`).
- ACE-Step render: handed to Keaton's live test — he stops the text model,
  opens Flowtunes, generates, and reports back. (`wg/ace_verify.py` +
  `wg/ace_probe.py` are the assistant-side harness if ever needed.)

## The card handoff

The retuned genre could be written but not yet heard: ACE-Step 1.5 Turbo needs
8 GiB GPU-addressable, and this card (RX 9070 XT, 16 GiB) had 0.77 GiB free
with strata-host — qwen4-35b, the agent's own text model, 43 GiB RSS — loaded.
`omarchy-models start ace-step-1.5-turbo-acestep` refused:

    Error: Not enough free memory right now: the model needs 8 GiB RAM and
    8 GiB GPU-addressable; 19.3 GiB RAM and 0.8 GiB GPU are free. Largest
    memory users: strata-host (43.0 GiB), ladybird-render (1.4 GiB), Hermes (1.0 GiB)

The app's own fit math didn't see it coming because `Models::discover()`
weighs free memory as `MemAvailable + GPUReclaim` (~22 GiB) against the
card's 8 GiB — RAM, not GPU-addressable — so the model reads "installed" and
Flow starts it straight into the daemon's refusal.

The precedent already exists on this machine: Neon's staged game-launcher
logic and `~/.local/bin/superwhisper-gpu-preflight.sh` both clear the card
the same way — Strata serves `GET /health` (reporting `"service": "strata"`
and `"loaded": true`) and `POST /unload`, which refuses with 409 while a
generation is active and never interrupts one. A lazy server
(`QWEN4_LAZY=1`) loads itself again when the next request comes, so nothing
has to put it back.

Flowtunes now does the same, inside `Models` so every start path is covered —
`Flow::play()`'s `whenModelReady` and the model sheet's `makeRoom()` both
funnel through `Models::start()`:

- `Models::start()` and `Models::makeRoom()` wrap the engine command in
  `roomForStrata()`.
- `roomForStrata()` probes the text model's `/health`; when Strata reports
  loaded it `POST /unload`s and re-asks every 2 s (409 means a generation is
  active, so ask again) up to a 45-probe deadline, then runs the engine
  command regardless.
- The URL resolves the way the lyricist resolves it — a handed-in URL, then
  `FLOWTUNES_LLM_URL`, then the `llm/url` setting — taken at its origin
  (`http://127.0.0.1:8080` from `http://127.0.0.1:8080/v1`).
- Nothing answering within 5 s, or no URL known, means the start goes out at
  once: the existing tests, with no fake Strata listening, stay green.

Tests (`FakeStrata`, a `QTcpServer` serving `/health` and a 409-capable
`/unload`): `aLoadedTextModelIsUnloadedBeforeTheMusicModelStarts`,
`anIdleTextModelIsLeftAlone`, `aBusyTextModelIsAskedAgainUntilItLetsGo`.

The live test: stop the text model (or leave it — the handoff does it), open
Flowtunes, pick J-Pop, generate. Note the lyricist lane needs :8080 alive at
compose time — if the text model is stopped first, ACE-Step's built-in LM
writes the lyrics and only the retuned caption steers the music.

## Method notes

- yt-dlp 2026.11.23 for metadata, descriptions and transcripts; the channel
  listing came from `--flat-playlist` on channel id UC4BuevD8hFpRxdoZh39mQcQ.
- librosa 1.0.1 note: `librosa.beat.tempo` moved to `librosa.feature.tempo`
  in 1.0; system Python is 3.14 (no numba), so the venv is Python 3.12 via uv.
- Tempo outliers at 123-172 BPM are half-time feels; the felt tempo of the
  catalog is ~62-118 with the center of gravity at 95-105.