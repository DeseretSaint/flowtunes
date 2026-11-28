#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <functional>

class Lyricist;
class Models;
class Playlists;
class QNetworkReply;

// An endless run of tunes in one genre, or a playlist played from the tunes
// already on disk. While a genre is picked, it has the music model make one
// tune after another, always keeping two ready behind the one playing, so the
// music never has to wait for the model. Every tune is saved in the genre's
// own folder in the user's music, with what made it in a sidecar beside it,
// and a genre that has tunes from before plays those first, in any order,
// before new ones. A playlist plays those same files in their own order,
// without the model at all.
class Flow : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList genres READ genres CONSTANT)
    // The genre playing, empty when none is, and the one played last time.
    Q_PROPERTY(QString genre READ genre NOTIFY changed)
    Q_PROPERTY(QString lastGenre READ lastGenre NOTIFY changed)
    // Whether a genre or a playlist is playing.
    Q_PROPERTY(bool active READ active NOTIFY changed)
    // The playlist playing, empty when a genre is, and its name to show.
    Q_PROPERTY(QString playlistId READ playlistId NOTIFY changed)
    Q_PROPERTY(QString playlistName READ playlistName NOTIFY changed)
    Q_PROPERTY(bool inPlaylist READ inPlaylist NOTIFY changed)
    // Which tune of the playlist it is, from 1, and how many it holds.
    Q_PROPERTY(int playlistIndex READ playlistIndex NOTIFY changed)
    Q_PROPERTY(int playlistCount READ playlistCount NOTIFY changed)
    Q_PROPERTY(bool canGoPrevious READ canGoPrevious NOTIFY changed)
    // The tune to play now: empty while the first one, or the next one after
    // a skip, is still being made.
    Q_PROPERTY(QUrl track READ track NOTIFY changed)
    // Where it is in the user's music, for the heart and the playlists.
    Q_PROPERTY(QString trackPath READ trackPath NOTIFY changed)
    // Its shape, how loud it is from start to end, as levels from 0 to 1.
    Q_PROPERTY(QVariantList wave READ wave NOTIFY changed)
    Q_PROPERTY(int bpm READ bpm NOTIFY changed)
    Q_PROPERTY(QString key READ key NOTIFY changed)
    // Its name: a sung tune's hook, or two words of its genre for one nobody
    // sings in, kept in the MP3's ID3 tag, where a tune of the user's own
    // has its name too. A tune from a language of its own has its English
    // translation under it, and its own script kept.
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString titleEn READ titleEn NOTIFY changed)
    Q_PROPERTY(QString titleJa READ titleJa NOTIFY changed)
    // Which tune of this flow it is, from 1.
    Q_PROPERTY(int number READ number NOTIFY changed)
    Q_PROPERTY(bool composing READ composing NOTIFY changed)
    // Whether the tunes are sung, with lyrics the model writes, or only played.
    Q_PROPERTY(bool lyrics READ lyrics WRITE setLyrics NOTIFY changed)
    // The language they're sung in.
    Q_PROPERTY(QString language MEMBER m_language)
    // Whether the tune playing was kept with the recipe that made it, so it
    // can be made again as it is or as a variation.
    Q_PROPERTY(bool hasRecipe READ hasRecipe NOTIFY changed)
    // Why there's nothing to play. While a tune plays, trouble making the
    // next one is tried again quietly, and said only once the music runs out.
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    // Each genre's tunes are in a folder of its name in `musicFolder`; an
    // empty one is the user's Music. The playlists and the lyricist are the
    // app's, and are optional so a flow of tunes still stands without them.
    explicit Flow(Models *models, const QString &musicFolder = {}, QObject *parent = nullptr,
                  Playlists *playlists = nullptr, Lyricist *lyricist = nullptr);

    QStringList genres() const;
    QString genre() const { return m_genre; }
    QString lastGenre() const;
    bool active() const { return !m_genre.isEmpty() || !m_playlistId.isEmpty(); }
    QString playlistId() const { return m_playlistId; }
    QString playlistName() const { return m_playlistName; }
    bool inPlaylist() const { return !m_playlistId.isEmpty(); }
    int playlistIndex() const { return inPlaylist() && m_playlistPos >= 0 ? m_playlistPos + 1 : 0; }
    int playlistCount() const { return int(m_playlistPaths.size()); }
    bool canGoPrevious() const { return inPlaylist() && !m_playlistPaths.isEmpty(); }
    QUrl track() const { return m_current.path.isEmpty() ? QUrl() : QUrl::fromLocalFile(m_current.path); }
    QString trackPath() const { return m_current.path; }
    QVariantList wave() const { return m_current.wave; }
    int bpm() const { return m_current.bpm; }
    QString key() const { return m_current.key; }
    QString title() const { return m_current.title; }
    QString titleEn() const { return m_current.titleEn; }
    QString titleJa() const { return m_current.titleJa; }
    int number() const { return m_number; }
    bool composing() const { return m_composing; }
    bool hasRecipe() const { return m_current.hasRecipe; }
    bool lyrics() const { return m_lyrics; }
    // Changes what the flow plays from the next tune on: the one playing
    // stays, and those ready behind it give way to the other kind.
    void setLyrics(bool lyrics);
    QString error() const { return m_error; }
    // Where a genre's tunes are.
    QString folder(const QString &genre) const;

    // Starts a flow of this genre in place of the one playing, starting the
    // music model first when it's set up but stopped. A playlist playing
    // gives way to it.
    Q_INVOKABLE void play(const QString &genre);
    // Plays a playlist from the tunes on disk, from `startIndex`, in place of
    // whatever was playing. It never asks anything of the music model.
    Q_INVOKABLE void playPlaylist(const QString &id, int startIndex = 0);
    Q_INVOKABLE void stop();
    // On to the next tune: the one playing has ended, or is skipped. In a
    // playlist it wraps from its end to its start.
    Q_INVOKABLE void next();
    // Back to the tune before this one. In a playlist it wraps from its
    // start to its end; a genre only ever goes on.
    Q_INVOKABLE void previous();
    Q_INVOKABLE void retry();
    // Makes the tune playing again from its saved recipe, as it was, or a
    // fresh variation of it.
    Q_INVOKABLE void regenerate(bool exact = true);
    Q_INVOKABLE void regenerateTrack(const QString &mp3Path, bool exact = true);
    // The tune couldn't be played. One that can't is passed over; when tune
    // after tune can't, the flow stops rather than have the model make more
    // that nobody hears.
    Q_INVOKABLE void playbackFailed(const QString &why);

    // A tune's length. Longer tunes mean fewer breaks in the music and less
    // of the model's time; this is as long as it stays good.
    static constexpr int trackSeconds = 180;
    // How many finished tunes wait behind the one playing.
    static constexpr int tunesAhead = 2;
    // A tune that fails is tried once more by itself after this long, since
    // a model that was just restarted or swapped out is soon back.
    int retryDelayMs = 3000;
    // A model asked to start that is still stopped after this long didn't start.
    int startGraceMs = 20000;
    // A tune's shape: how loud each part of it is from start to end, as
    // `waveBars` levels from 0 to 1, out of its sound as 16-bit mono samples.
    static QVariantList shapeOf(const QByteArray &samples);
    static constexpr int waveBars = 96;
    // A tune's file name: when it was made, then its tempo and key when the
    // model said them, which is where they're read back from, and
    // `-instrumental` at its end when nobody sings in it. A file without
    // that ending, whoever made it, counts as sung.
    static QString fileName(const QDateTime &when, int bpm, const QString &key, bool lyrics = false);
    static bool sungOf(const QString &fileName);
    // How many lines of a written-out song are words to sing, rather than
    // its parts' names in brackets.
    static int sungLines(const QString &lyrics);
    // The model asked for lyrics doesn't always write any, so it's asked
    // again, this many times at most for one tune.
    static constexpr int lyricsTries = 6;
    // A sung tune's name: the line its lyrics sing most, the first of them
    // when none comes back, cut to a title's length.
    static QString hookOf(const QString &lyrics);
    // An MP3 with its ID3 tag, if it had one, swapped for one naming it.
    static QByteArray titled(const QByteArray &mp3, const QString &title);
    // The name in an MP3's ID3 tag, empty when it has none.
    static QString titleOf(const QString &path);
    static int bpmOf(const QString &fileName);
    static QString keyOf(const QString &fileName);

signals:
    void changed();

private:
    struct Track {
        QString path;
        QVariantList wave;
        int bpm = 0;
        QString key;
        QString title;
        QString titleEn;
        QString titleJa;
        QString genre;
        QString lyrics;
        QString lyricsJa;
        QString vocalLanguage;
        bool sung = false;
        bool hasRecipe = false;
        QJsonObject recipe;
        // Made by this flow, rather than found in the genre's folder.
        bool made = false;
    };
    using Done = std::function<void(const QByteArray &result)>;

    QNetworkReply *send(const QString &method, const QString &path, const QJsonObject &body = {});
    // Makes another tune when one is wanted and the model is ready, starting
    // the model when it's set up but stopped, whether it never ran or stopped
    // in the middle of the flow. `again` tries a start that failed.
    void pump(bool again = false);
    void compose();
    // Asks the music model to write a song with these words (empty for its
    // own), then renders it, naming it with these.
    void submitSong(const QString &caption, const QString &lyrics, const QString &language, bool sung,
                    const QString &titleRomaji, const QString &titleJa, const QString &titleEn,
                    const QString &lyricsJa);
    void render(Track track, const QJsonObject &body, bool sung);
    bool effectiveLyrics() const;
    // Hands the model a job, follows it until it's done, and gives its result to `done`.
    void submit(const QString &path, const QJsonObject &body, Done done);
    void poll();
    void cancelJob(const QString &id);
    // Hands the model a job of its own, apart from the flow's, and follows it
    // without touching what's playing until it's done.
    void post(const QString &path, const QJsonObject &body, std::function<void(bool, const QByteArray &)> done);
    void pollJob(const QString &id, int run, std::function<void(bool, const QByteArray &)> done);
    // Reads a tune's shape with ffmpeg, then queues it.
    void shape(Track track);
    void enqueue(const Track &track);
    void advance();
    void fail(const QString &error);
    // Drops everything of the flow in hand: its job, its queue, its error.
    void reset();
    // Finds the genre's tunes from before, of the kind being played.
    void gather();
    // A tune as the sidecar and its file name describe it.
    Track trackOf(const QString &path) const;
    // Plays the playlist's tune at this place, going this way over the ones
    // that can't be read, and wrapping at either end.
    void loadPlaylist(int index, int direction);
    void tryPlaylistAt(int index, int direction, int attempts, int run, int token);
    // Reads a file's shape with ffmpeg, saying whether there was sound in it.
    void measure(const QString &path, int run, int token, std::function<void(bool, const QVariantList &)> done);
    // Asks this machine's language model for the English under a tune's name
    // that hasn't one, once, and keeps the answer beside the tune.
    void maybeTranslate(const Track &track);
    // Waits for the music model to be ready, starting it when it's stopped.
    void whenModelReady(int run, std::function<void(bool)> done, int waited = 0);
    void regenerateExact(const QString &source, const QJsonObject &recipe, int run);
    void regenerateVariation(const QString &source, const QJsonObject &recipe, const QString &lyrics,
                             const QString &vocalLanguage, int duration, int run);
    void saveRegenerated(const QString &source, const QJsonObject &recipe, const QByteArray &rendered, int run);

    Models *m_models;
    Playlists *m_playlists = nullptr;
    Lyricist *m_lyricist = nullptr;
    QString m_musicFolder;
    QNetworkAccessManager m_network;
    QTimer m_poll;
    QTimer m_again;
    QTimer m_patience;
    // Tunes that couldn't be made in a row, and why the last one couldn't.
    int m_failures = 0;
    QString m_trouble;
    // Tunes that couldn't be played in a row.
    int m_unplayed = 0;
    // Times in a row the model wrote a tune with no words when asked for some.
    int m_unsung = 0;
    // The model was asked to start and stayed stopped.
    bool m_stalled = false;

    QString m_genre;
    bool m_lyrics = false;
    bool m_lastVocals = true;
    QString m_language = "en";
    Track m_current;
    QList<Track> m_queue;
    // The genre's tunes from before that this flow hasn't played yet.
    QStringList m_library;
    int m_number = 0;
    // The model is making a tune.
    bool m_composing = false;
    // A tune is on its way into the queue: being made, or having its shape read.
    bool m_filling = false;
    // The model has been asked to start for this flow, which is asked once.
    bool m_asked = false;
    QString m_error;
    QString m_job;
    Done m_done;
    // Which flow is in hand: answers to an earlier one's requests are dropped.
    int m_run = 0;
    // The playlist playing, its tunes in order, and where in them it is.
    QString m_playlistId;
    QString m_playlistName;
    QStringList m_playlistPaths;
    int m_playlistPos = -1;
    // Which load of a playlist's tune is in hand: a skip drops the one before.
    int m_playlistToken = 0;
    // Tunes whose translation is asked for, so one is never asked twice over.
    QSet<QString> m_translating;
};
