#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

// The user's Favorites and their own playlists, kept as ordinary Extended
// M3U8 files beside the music rather than in a database. Favorites is always
// there, first, and can't be renamed or removed; the rest are whatever
// `.m3u8` files the Playlists folder holds, sorted by name for display.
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

    // Playlists live in `musicFolder`/Playlists; an empty folder is the
    // user's Music.
    explicit Playlists(const QString &musicFolder = {}, QObject *parent = nullptr);

    QString playlistsFolder() const { return m_playlistsDir; }
    QVariantList items() const;
    Q_INVOKABLE QVariantList tracks(const QString &id) const;
    Q_INVOKABLE QString create(const QString &name);
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE bool rename(const QString &id, const QString &newName);
    Q_INVOKABLE bool addTrack(const QString &id, const QString &mp3Path, const QString &title = {},
                              int durationSeconds = 180);
    Q_INVOKABLE bool removeTrack(const QString &id, const QString &mp3Path);
    Q_INVOKABLE bool toggleTrack(const QString &id, const QString &mp3Path, const QString &title = {},
                                 int durationSeconds = 180);
    Q_INVOKABLE bool toggleFavorite(const QString &mp3Path, const QString &title = {}, int durationSeconds = 180);
    Q_INVOKABLE bool contains(const QString &id, const QString &mp3Path) const;
    Q_INVOKABLE bool isFavorite(const QString &mp3Path) const;
    Q_INVOKABLE QStringList playlistsForTrack(const QString &mp3Path) const;
    Q_INVOKABLE QString nameOf(const QString &id) const;
    QStringList trackPaths(const QString &id) const;
    Q_INVOKABLE void reload();

    // A file name for a playlist's display name, safe to use as an id:
    // lower-case ASCII words joined by single hyphens, never a path.
    static QString slugFor(const QString &name);
    // Whether an id can name a file in the Playlists folder without walking
    // out of it.
    static bool isValidId(const QString &id);
    // The playlist as an Extended M3U8. Tracks inside `musicFolder` are
    // written relative to the playlist's own folder, the rest absolute.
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
