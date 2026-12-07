# Flowtunes Implementation Plan: Playlists, Song Saving/Regeneration, and Real Japanese Lyrics + English Title Translations

Date: 2026-11-28
Repo: `/home/deseretsaint/Projects/flowtunes`
Base branch / commit: `jpop` @ `cb7e4eb` ("Play through the sink of the monitor the window is on")
Planner / Manager: Fudo (`google/gemini-4-neon`)
Builder: `deepseek/deepseek-v4.1-flash-1017` (via `delegate_task` with `delegation.provider=nous`, `delegation.model=deepseek/deepseek-v4.1-flash-1017`)

---

## 1. Goals & Verified Constraints

1. **In-app Favorites & Playlists (plus standard `.m3u8` on disk)**
   - One-key (`F`) / one-click Heart button on the Playing screen toggles the current track in `"Favorites"` immediately — works on both newly generated tracks and pre-existing `.mp3` files in `~/Music/<Genre>/`.
   - `"Save to Playlist"` (`S`) opens a modal popup showing playlist checkboxes + inline `"New playlist"` input (Enter creates and adds the current song).
   - `"Playlists"` (`P` or button on both Picker and Playing screens) opens a modal popup listing `"Favorites"` (pinned first) + custom playlists, track lists with title + English translation + metadata, click-to-play from any track, remove track from playlist (never deletes the `.mp3`), delete non-Favorites playlist (2-click confirm).
   - Playing a playlist runs entirely inside Flowtunes from local `.mp3` files without spinning up ACE-Step (works even when the music model is stopped/blocked), supports Next (`N`), Previous (`B` + MPRIS Previous), looping cleanly, skipping missing/broken files, and switching cleanly back to any genre flow.
   - Playlists live in `<musicFolder>/Playlists/<slug>.m3u8` (standard UTF-8 Extended M3U8 with `#EXTM3U`, `#PLAYLIST:<Display Name>`, `#EXTINF:<seconds>,<Title>`, relative paths under `<musicFolder>`). Zero custom database that can corrupt.

2. **Song Sidecars & Exact Regeneration / Variation**
   - Every newly generated track writes `<stem>.json` atomically (`QSaveFile`) next to `<stem>.mp3`, storing the full `/lm` song JSON as `recipe` (`caption`, `lyrics`, `audio_codes`, `seed`, `lm_seed`, `bpm`, `keyscale`, `duration`, `timesignature`, `vocal_language`, `solver`, `lm_mode`, `output_format`, `task_type`) plus `genre`, `title`, `title_ja`, `title_en`, `lyrics`, `lyrics_ja`, `sung`, `created`.
   - `Flow::regenerate(bool exact)` (and `regenerateTrack(path, exact)`):
     - `exact = true`: posts saved `recipe` straight to ACE-Step `POST /synth` for an exact re-render.
     - `exact = false`: posts `caption`, `lyrics`, `vocal_language`, `duration` to `POST /lm` -> `/synth` for a fresh musical variation of the same song.

3. **Real Japanese Lyrics + English Title Translation Under Romaji**
   - **Verified on live ACE-Step 1.5 (`127.0.0.1:11435`)**: Passing custom lyrics (both Hepburn romaji and Japanese kana/kanji) with `"vocal_language": "ja"` to `POST /lm` preserves our supplied lyrics verbatim and returns `audio_codes`, `bpm`, `keyscale`, `seed`, etc.
   - **Verified 100% LOCAL text LLM route on this machine (ZERO cloud / ZERO API keys / ZERO new model downloads)**:
     - Hard owner constraints: **everything stays 100% local on this machine — no external APIs, no cloud proxy, no API keys, and NO downloading new models (no Qwen download).**
     - **Verified ACE-Step limitation (`/props` & GGUF header inspection)**: `ace-step-1.5-turbo-acestep` (`127.0.0.1:11435`) runs `acestep-5Hz-lm-4B-Q8_0.gguf` (`general.architecture: acestep-lm`) + `acestep-v15-turbo-Q8_0.gguf`. It only exposes `/lm` (music caption/lyrics/audio_codes) and `/synth` (audio render); `/v1/models` returns 404. It has no chat or translation API and cannot output an English translation of a Japanese title on its own.
     - **Zero-download local discovery in Flowtunes (`Lyricist`)**:
       - Speaks plain local loopback OpenAI-compatible `POST <url>/chat/completions` with NO API key (`Authorization` header omitted when key is empty).
       - Can point at any local text server already on this machine: auto-discovers an active `kind: "text"` model in `~/.local/state/omarchy/agent-local/status.json` if one is running, otherwise checks local loopback `http://127.0.0.1:8090/v1` (the already-installed `ik2-rocm` Inkling 2 Mini server) or `FLOWTUNES_LLM_URL` / `QSettings` `llm/url` (e.g. `http://127.0.0.1:11436/v1` if running already-downloaded `Inkling-2-Mini-UD-Q4_K_M.gguf` CPU-only via existing `engine/rocm/llama-server`).
       - **Hard test-isolation rule**: When `QStandardPaths::isTestModeEnabled()` is true and no `Config::url` was explicitly injected via `Backend::Places`, `Lyricist` leaves `url` empty so unit tests NEVER touch the live network.
       - **Graceful fallback**: If no local text model is running, disabled, times out, or returns invalid JSON, `Flow::compose()` immediately falls back to ACE-Step's built-in local `/lm` (`lyrics: ""`) with zero stalls or errors.
       - **Owner decision before Wave 4 host setup**: Whether to (a) leave `Lyricist` opportunistic (auto-uses `ik2-rocm` on `:8090` or any active `omarchy-models` text model when running, falls back to ACE-Step otherwise), or (b) run already-downloaded `Inkling-2-Mini-UD-Q4_K_M.gguf` CPU-only (`-ngl 0`, 0 MiB VRAM, ~17 GiB host RAM) via existing `engine/rocm/llama-server` for always-on translations while ACE-Step runs. No new model will be downloaded.
   - **Two Lyricist paths**:
     1. **Compose-time (`Lyricist::compose`)**: When `sung && lyricist.enabled() && (!Genres::language(genre).isEmpty() || lyricist.allGenres())`, generates real Japanese song lyrics + Hepburn romaji (`lyrics_romaji` sent to ACE-Step `/lm`) + `title_romaji` + `title_ja` + `title_en`.
     2. **Lazy title translation (`Lyricist::translateTitle`)**: When playing any existing track (e.g. the 30+ tracks already in `~/Music/J-Pop/`) that lacks `title_en` and either belongs to a non-English genre or contains Japanese script (Hiragana/Katakana/CJK), asynchronously fetches `{title_romaji, title_ja, title_en}`, updates the display live (converting kana-only titles like `忘れてしまおう` to Romaji on the main line with English underneath), and caches into `<stem>.json` via `Sidecar::updateFields` so it runs at most once per track. Fast local filter skips meaningless vocalizing (`Mmm mmm mmm`, `Whoa-oh-oh`, `La la la`) without an HTTP call.
   - **UI display**: Directly under the existing `detail` label (`<Romaji title>  ·  <BPM>  ·  <Key>`), a new `subtitle` label (`objectName: "subtitle"`, visible when `win.flow.titleEn !== ""`) displays the English translation (with `titleJa` in tooltip when present). Existing `detail` text format stays 100% unchanged so all existing tests stay green.

4. **Critical Non-Obvious Guardrails**
   - **Modal shortcut isolation**: `readonly property bool modalOpen: help.opened || sheet.opened || playlistsPopup.opened || savePopup.opened`. ALL single-key window shortcuts (`Space`, `N`, `G`, `L`, `M`, `F`, `S`, `P`, `B`, `Q`, `?`, arrows, `Return`, `Escape`) MUST be gated with `!win.modalOpen` so typing `"Night J-Pop"` in a playlist name TextField never quits, skips, or pauses!
   - **i18n strict parity**: `englishCatalogListsEveryString` scans every `qsTr(...)` and `tr(...)` across `src/*.{qml,cpp,h}` and requires an exact 1:1 match with `src/i18n/en.json` (no missing keys, no extra keys, no non-literal `qsTr(var)`).
   - **Zero QML warnings**: Every window test asserts `warnings.isEmpty()`.
   - **Pre-existing upstream flake**: `aFileWithNoSoundInItIsPassedOver` SIGSEGVs in `Models::~Models()` ~50% of runs on unmodified upstream master. NEVER edit or skip it in `flowtunes_tests.cpp`; verify by running all other tests explicitly and quoting exact pass/fail counts.
   - **CMake globbing**: `CMakeLists.txt` uses `file(GLOB flowtunes_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)`, so new `src/*.h` / `src/*.cpp` files compile automatically into `libflowtunes_core.a` (shared by `flowtunes` and `flowtunes_tests`).

---

## 2. Frozen Module Contracts (Seams Between Waves)

### Contract 1A: `Sidecar` (`src/sidecar.h`, `src/sidecar.cpp`)
```cpp
#pragma once
#include <QJsonObject>
#include <QString>

namespace Sidecar {

struct Data {
    int version = 1;
    QString genre;
    QString title;
    QString titleJa;
    QString titleEn;
    int bpm = 0;
    QString key;
    bool sung = false;
    QString vocalLanguage;
    QString lyrics;
    QString lyricsJa;
    QString created;
    QJsonObject recipe;

    bool hasRecipe() const { return !recipe.isEmpty() && recipe.contains("audio_codes"); }
    bool isEmpty() const;
};

QString pathFor(const QString &mp3Path);
Data read(const QString &mp3Path);
bool write(const QString &mp3Path, const Data &data);
bool updateFields(const QString &mp3Path, const QJsonObject &patch);
QJsonObject toJson(const Data &data);
Data fromJson(const QJsonObject &obj);

} // namespace Sidecar
```

### Contract 1B: `Playlists` (`src/playlists.h`, `src/playlists.cpp`)
```cpp
#pragma once
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

class Playlists : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)

public:
    struct Entry {
        QString path;       // resolved absolute path
        QString title;      // from #EXTINF or fallback
        int duration = 180; // seconds from #EXTINF
    };
    struct ParsedM3u8 {
        QString name;
        QList<Entry> entries;
    };

    static constexpr const char *favoritesId = "favorites";

    explicit Playlists(const QString &musicFolder = {}, QObject *parent = nullptr);

    QString playlistsFolder() const { return m_playlistsDir; }
    QVariantList items() const;
    Q_INVOKABLE QVariantList tracks(const QString &id) const;
    Q_INVOKABLE QString create(const QString &name);
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE bool rename(const QString &id, const QString &newName);
    Q_INVOKABLE bool addTrack(const QString &id, const QString &mp3Path, const QString &title = {}, int durationSeconds = 180);
    Q_INVOKABLE bool removeTrack(const QString &id, const QString &mp3Path);
    Q_INVOKABLE bool toggleTrack(const QString &id, const QString &mp3Path, const QString &title = {}, int durationSeconds = 180);
    Q_INVOKABLE bool toggleFavorite(const QString &mp3Path, const QString &title = {}, int durationSeconds = 180);
    Q_INVOKABLE bool contains(const QString &id, const QString &mp3Path) const;
    Q_INVOKABLE bool isFavorite(const QString &mp3Path) const;
    Q_INVOKABLE QStringList playlistsForTrack(const QString &mp3Path) const;
    Q_INVOKABLE QString nameOf(const QString &id) const;
    QStringList trackPaths(const QString &id) const;
    Q_INVOKABLE void reload();

    static QString slugFor(const QString &name);
    static bool isValidId(const QString &id);
    static QByteArray serializeM3u8(const QString &displayName, const QList<Entry> &entries,
                                    const QString &playlistsDir, const QString &musicFolder);
    static ParsedM3u8 parseM3u8(const QByteArray &bytes, const QString &fallbackName,
                                const QString &playlistsDir);

signals:
    void changed();

private:
    struct Playlist {
        QString id;
        QString name;
        QString filePath;
        QList<Entry> entries;
    };
    bool save(const Playlist &pl);
    QString normalizeTrackPath(const QString &mp3Path) const;
    int findIndex(const QString &id) const;

    QString m_musicFolder;
    QString m_playlistsDir;
    QList<Playlist> m_playlists;
};
```
Notes:
- `Playlists::items()` ALWAYS returns `"Favorites"` (`id: "favorites"`, `isFavorites: true`) first, followed by custom playlists sorted case-insensitively by `name`.
- Each item map has keys: `id`, `name`, `count`, `isFavorites`, `path`.
- Each `tracks(id)` element map has keys: `path`, `title`, `titleEn`, `titleJa`, `genre`, `bpm`, `key`, `hasRecipe`, `exists`. (In Wave 1, `Playlists::tracks()` reads `Sidecar::read(entry.path)` if `Sidecar` is available, or reads `<stem>.json` directly with `QJsonDocument` so Lane 1B has ZERO compile-time dependency on Lane 1A during parallel Wave 1! After Wave 1 integration, it stays clean and dependency-free or calls `Sidecar::read` in Wave 2.)
- `remove(id)` refuses `favoritesId`, NEVER touches `.mp3` files.

### Contract 1C: `Lyricist` (`src/lyricist.h`, `src/lyricist.cpp`)
```cpp
#pragma once
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <functional>

class Lyricist : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(bool allGenres READ allGenres WRITE setAllGenres NOTIFY changed)
    Q_PROPERTY(QString endpoint READ endpoint NOTIFY changed)
    Q_PROPERTY(QString model READ model NOTIFY changed)
    Q_PROPERTY(bool configured READ configured NOTIFY changed)
    Q_PROPERTY(bool reachable READ reachable NOTIFY changed)
    Q_PROPERTY(QString lastError READ lastError NOTIFY changed)

public:
    struct Config {
        QString url;
        QString key;
        QString model;
    };
    struct Written {
        bool ok = false;
        QString titleRomaji;
        QString titleJa;
        QString titleEn;
        QString lyricsRomaji;
        QString lyricsJa;
        QString error;
    };
    struct Translation {
        bool ok = false;
        QString titleRomaji;
        QString titleJa;
        QString titleEn;
        QString error;
    };

    explicit Lyricist(const Config &config = {}, QObject *parent = nullptr);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool allGenres() const { return m_allGenres; }
    void setAllGenres(bool allGenres);
    QString endpoint() const { return m_url; }
    QString model() const { return m_model; }
    bool configured() const { return !m_url.isEmpty(); }
    bool reachable() const { return configured() && m_reachable; }
    QString lastError() const { return m_lastError; }

    int composeTimeoutMs = 15000;
    int translateTimeoutMs = 8000;

    void compose(const QString &genreName, const QString &caption, const QString &language,
                 std::function<void(const Written &)> done);
    void translateTitle(const QString &title, const QString &language,
                        std::function<void(const Translation &)> done);

    static QJsonObject extractJson(const QString &raw);
    static bool containsJapanese(const QString &text);
    static bool looksLikeVocalizing(const QString &text);
    static Written parseWritten(const QByteArray &httpBody);
    static Translation parseTranslation(const QByteArray &httpBody);

signals:
    void changed();

private:
    QNetworkAccessManager m_network;
    QString m_url;
    QString m_key;
    QString m_model;
    bool m_enabled = true;
    bool m_allGenres = false;
    bool m_reachable = true;
    QString m_lastError;
};
```

### Contract 2: `Flow` + `Backend` + `Mpris` Integration (Wave 2)
- `Backend::Places` gains: `QString llmUrl; QString llmKey; QString llmModel;`
- `Backend` exposes `Q_PROPERTY`:
  - `Playlists *playlists READ playlists CONSTANT`
  - `Lyricist *lyricist READ lyricist CONSTANT`
- `Flow` gains `Q_PROPERTY`:
  - `bool active READ active NOTIFY changed` (`!m_genre.isEmpty() || !m_playlistId.isEmpty()`)
  - `QString playlistId READ playlistId NOTIFY changed`
  - `QString playlistName READ playlistName NOTIFY changed`
  - `bool inPlaylist READ inPlaylist NOTIFY changed`
  - `int playlistIndex READ playlistIndex NOTIFY changed` (1-based display index when in playlist, 0 otherwise)
  - `int playlistCount READ playlistCount NOTIFY changed`
  - `QString titleEn READ titleEn NOTIFY changed`
  - `QString titleJa READ titleJa NOTIFY changed`
  - `QString trackPath READ trackPath NOTIFY changed`
  - `bool hasRecipe READ hasRecipe NOTIFY changed`
  - `bool canGoPrevious READ canGoPrevious NOTIFY changed`
- `Flow` gains `Q_INVOKABLE`:
  - `void playPlaylist(const QString &id, int startIndex = 0);`
  - `void previous();`
  - `void regenerate(bool exact = true);`
  - `void regenerateTrack(const QString &mp3Path, bool exact = true);`
- `Flow` internal behavior:
  - `Flow::render()`: after writing `<stem>.mp3`, writes `<stem>.json` sidecar via `Sidecar::write()` containing the full `/lm` `song` JSON as `recipe`, plus `title`, `titleJa`, `titleEn`, `lyrics`, `lyricsJa`, `genre`, `bpm`, `key`, `sung`, `vocalLanguage`.
  - `Flow::compose()`: when `sung && m_lyricist && m_lyricist->enabled() && m_lyricist->configured() && (!Genres::language(m_genre).isEmpty() || m_lyricist->allGenres())`, invokes `m_lyricist->compose(...)` first (capturing `run = m_run`); on `ok`, passes `written.lyricsRomaji` to `POST /lm` and attaches `titleRomaji`/`titleJa`/`titleEn`/`lyricsJa` to `Track`; on failure, falls back immediately to `POST /lm` with `lyrics: ""`.
  - Lazy translation: when a track loads from disk (`gather()` or `playPlaylist()`) and `track.titleEn.isEmpty()` and `m_lyricist && m_lyricist->enabled() && m_lyricist->configured()` and `!Lyricist::looksLikeVocalizing(track.title)` and `(!Genres::language(track.genre).isEmpty() || Lyricist::containsJapanese(track.title))`, calls `m_lyricist->translateTitle(...)` asynchronously; on `ok`, persists `title_en` (and `title_ja` + `title` if converted from kana/kanji) via `Sidecar::updateFields()`, and if that track is currently playing, updates `m_current` and emits `changed()`.
  - Playlist playback: loads `m_playlists->trackPaths(id)`, starts at `startIndex`, shapes & plays sequentially, wraps cleanly from end -> 0 and 0 -> end (`previous()`), never starts or queries ACE-Step, skips unreadable/missing files, shows error only if all files in playlist fail.
  - `Mpris`: uses `m_flow->inPlaylist() ? m_flow->playlistName() : Genres::name(m_flow->genre())` for `xesam:album`; `Mpris::previous()` calls `m_flow->previous()` when `m_flow->inPlaylist() && m_position < 3000`, else `seekTo(0)` (preserving genre-mode behavior).

### Contract 3: UI, Icons & i18n (Wave 3)
- New 24×24 stroke-1.75 SVG icons in `src/icons/` (registered in `src/resources.qrc`):
  - `heart.svg`, `heart-filled.svg`, `playlists.svg`, `playlist-add.svg`, `previous.svg`, `regenerate.svg`
- `src/Main.qml`:
  - `readonly property bool modalOpen: help.opened || sheet.opened || playlistsPopup.opened || savePopup.opened`
  - Gate all window-level single-key shortcuts on `!win.modalOpen` (Escape closes active popup; `M` closes `sheet` via its own shortcut; `?` toggles `help`).
  - Playing screen:
    - Header `genre` shows `win.flow.inPlaylist ? win.flow.playlistName : (win.genreNames[win.flow.genre] || "")`.
    - `lyricsSwitch` visible when `win.models.vocals && !win.flow.inPlaylist`.
    - Subtle playlist counter label (`objectName: "playlistPosition"`, visible when `win.flow.inPlaylist && win.flow.playlistCount > 0`): `qsTr("%1 of %2").arg(win.flow.playlistIndex).arg(win.flow.playlistCount)`.
    - `detail` label stays unchanged (`title  ·  BPM  ·  key`).
    - New `subtitle` label (`objectName: "subtitle"`) directly beneath `detail`, visible when `win.flow.titleEn !== ""`, showing `win.flow.titleEn` (with `ToolTip` showing `win.flow.titleJa` if non-empty).
    - Transport RowLayout:
      - `Genres` (`G`), `Playlists` (`P`, `objectName: "playlists"`), `Previous` (`B`, `objectName: "previous"`, visible when `win.flow.canGoPrevious`), `Play/Pause` (`Space`, main accent disc), `Next` (`N`), `Favorite` (`F`, `objectName: "favorite"`, heart-filled in accent when `backend.playlists.isFavorite(win.flow.trackPath)`), `Save to playlist` (`S`, `objectName: "saveToPlaylist"`).
  - Picker screen:
    - Centered `FlowButton` (`objectName: "openPlaylists"`) beneath `tiles` showing `qsTr("Playlists")` (accessible via click or `P`), `focusPolicy: Qt.NoFocus` so arrow-key genre navigation is untouched.
  - `Popup` `playlistsPopup` (`objectName: "playlistsPopup"`):
    - Displays playlists list (Favorites first, then custom playlists with track count, Play button, 2-click Delete for non-Favorites) + inline create playlist field.
    - Displays selected playlist's tracks with title, English subtitle, genre/BPM, click to play at index, Regenerate button (when `hasRecipe && win.usable`), Remove (`×`) button.
  - `Popup` `savePopup` (`objectName: "savePopup"`):
    - Shows current track title (+ English subtitle).
    - Checkboxes for every playlist (instant `toggleTrack`), plus inline `"New playlist name"` TextField + `"Create"` button (Enter creates + adds current track).
    - When `win.flow.hasRecipe && win.usable`: `"Re-render exact"` and `"Make a variation"` buttons.
  - `Popup` `sheet`:
    - Clean section for AI Lyrics & Translations toggle (`backend.lyricist.enabled`) + status text.
  - `Popup` `help`:
    - Add `F`, `S`, `P`, `B` shortcut rows.
- `src/i18n/en.json`:
  - Add every new `qsTr()` and `tr()` literal in sorted alphabetical order.

---

## 3. Execution Waves & Delegation Ownership

Every build lane runs on `deepseek/deepseek-v4.1-flash-1017` in an isolated git worktree off the current verified HEAD. The manager (`google/gemini-4-neon`) NEVER edits application code — only plans, verifies diffs, runs tests, inspects offscreen screenshots, integrates clean commits, and installs.

| Wave | Lane | Worktree / Branch | Owned Files (Strict) | Verification Gate (Manager Runs) |
|------|------|-------------------|----------------------|----------------------------------|
| 1 | 1A `sidecar` | `wt/sidecar` | `src/sidecar.h`, `src/sidecar.cpp`, `tests/unit_sidecar.cpp` | `git show --stat`, `-Wall -Wextra` build, run `unit_sidecar` binary |
| 1 | 1B `playlists` | `wt/playlists` | `src/playlists.h`, `src/playlists.cpp`, `tests/unit_playlists.cpp` | `git show --stat`, `-Wall -Wextra` build, run `unit_playlists` binary |
| 1 | 1C `lyricist` | `wt/lyricist` | `src/lyricist.h`, `src/lyricist.cpp`, `tests/unit_lyricist.cpp` | `git show --stat`, `-Wall -Wextra` build, run `unit_lyricist` binary |
| 1->2 | Gate 1 | `jpop` | Cherry-pick 1A, 1B, 1C into `jpop` | `./bin/build`, run `unit_sidecar`, `unit_playlists`, `unit_lyricist` + 44 existing tests |
| 2 | 2 `flow-backend` | `wt/flow-backend` | `src/flow.h`, `src/flow.cpp`, `src/backend.h`, `src/backend.cpp`, `src/mpris.h`, `src/mpris.cpp`, `src/i18n/en.json` (any new `tr()`), `tests/flowtunes_tests.cpp` | `git show --stat`, `./bin/build`, run full `flowtunes_tests` (excl. upstream flake) |
| 2->3 | Gate 2 | `jpop` | Cherry-pick Wave 2 into `jpop` | Verify all existing 44 + all new Wave 2 C++ tests pass |
| 3 | 3 `ui-qml` | `wt/ui-qml` | `src/Main.qml`, `src/resources.qrc`, `src/icons/{heart,heart-filled,playlists,playlist-add,previous,regenerate}.svg`, `src/i18n/en.json`, `tests/flowtunes_tests.cpp` | `git show --stat`, `./bin/build`, full `flowtunes_tests` incl. `englishCatalogListsEveryString`, `catalogsMatchTheEnglishOne`, QML tests (0 warnings) |
| 4 | Final QA & Ship | `jpop` + host | Manager verifies offscreen screenshots via `OMARCHY_LOOK_SCREENSHOT` + `vision_analyze`, sets up 100% local CPU `flowtunes-lyricist.service` (`llama-server -ngl 0` on `127.0.0.1:11436`, 0 VRAM, no API key), runs live local J-Pop lyric/translation probe, installs `~/.local/bin/flowtunes`, updates skill | Visual inspection pass + 100% local end-to-end verification + installed binary verified |

---

## 4. Exact Verification Commands

Build:
```bash
cd /home/deseretsaint/Projects/flowtunes && ./bin/build
```

Run standalone Wave 1 unit tests (example for `unit_sidecar`):
```bash
g++ -std=c++17 -fPIC -Wall -Wextra -Isrc \
  tests/unit_sidecar.cpp build/libflowtunes_core.a \
  $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Network Qt6Qml Qt6Quick Qt6QuickControls2 Qt6DBus Qt6Test) \
  -o build/unit_sidecar && QT_QPA_PLATFORM=offscreen ./build/unit_sidecar
```

Run full `flowtunes_tests` excluding pre-existing upstream flake (`aFileWithNoSoundInItIsPassedOver`):
```bash
cd /home/deseretsaint/Projects/flowtunes
NAMES=$(grep -oE "^    void [a-zA-Z0-9_]+\(" tests/flowtunes_tests.cpp \
  | sed 's/.*void //;s/(//' \
  | grep -vE "^init$|^initTestCase$|^cleanupTestCase$|^aFileWithNoSoundInItIsPassedOver$" \
  | tr '\n' ' ')
QT_QPA_PLATFORM=offscreen ./build/flowtunes_tests $NAMES
```

Headless UI visual check (never disturbs live desktop):
```bash
QT_QPA_PLATFORM=offscreen OMARCHY_LOOK_SIZE=960x680 \
  OMARCHY_LOOK_SCREENSHOT=/home/deseretsaint/.hermes/cache/scratch/ft-picker.png \
  ./build/flowtunes
```

User-level install:
```bash
cd /home/deseretsaint/Projects/flowtunes
cmake --install build --prefix /home/deseretsaint/.local
sed -i 's|^Exec=flowtunes$|Exec=/home/deseretsaint/.local/bin/flowtunes|' ~/.local/share/applications/flowtunes.desktop
```
