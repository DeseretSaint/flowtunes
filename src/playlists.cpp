#include "playlists.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

const QString favorites = QStringLiteral("favorites");

// Every line of an M3U8 is one line: a title or name with a newline in it
// would otherwise read back as another track.
QString oneLine(const QString &text) {
    QString line = text;
    line.replace('\r', ' ');
    line.replace('\n', ' ');
    return line;
}

bool underFolder(const QString &folder, const QString &path) {
    if (folder.isEmpty())
        return false;
    const QString root = QDir::cleanPath(folder);
    if (path == root)
        return true;
    const QString prefix = root.endsWith('/') ? root : root + '/';
    return path.startsWith(prefix);
}

int durationOf(const QString &text) {
    bool ok = false;
    const double seconds = text.trimmed().toDouble(&ok);
    if (!ok || !std::isfinite(seconds) || seconds <= 0.0 || seconds > double(std::numeric_limits<int>::max()))
        return 180;
    return qRound(seconds);
}

QJsonObject sidecarJson(const QString &mp3Path) {
    const QFileInfo info(mp3Path);
    QFile file(info.absolutePath() + '/' + info.completeBaseName() + ".json");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return {};
    return document.object();
}

QString stringOf(const QJsonObject &object, const QString &key, const QString &alternative = {}) {
    QString value = object.value(key).toString();
    if (value.isEmpty() && !alternative.isEmpty())
        value = object.value(alternative).toString();
    return value;
}

int integerOf(const QJsonObject &object, const QString &key) {
    const QJsonValue value = object.value(key);
    if (value.isString())
        return value.toString().toInt();
    return value.toInt();
}

// The tempo and key Flow writes into a tune's name, and the looser spellings
// a file from elsewhere might use.
int bpmFromFileName(const QString &fileName) {
    static const QRegularExpression made(QStringLiteral("^\\d{8}-\\d{6}-(\\d+)bpm"));
    const QRegularExpressionMatch match = made.match(fileName);
    if (match.hasMatch())
        return match.captured(1).toInt();

    static const QRegularExpression loose(
        QStringLiteral("(?:^|[-_\\s])(\\d{2,3})\\s*bpm(?=$|[-_.\\s])"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch looseMatch = loose.match(fileName);
    if (!looseMatch.hasMatch())
        return 0;
    const int bpm = looseMatch.captured(1).toInt();
    return bpm >= 20 && bpm <= 400 ? bpm : 0;
}

QString keyFromFileName(const QString &fileName) {
    static const QRegularExpression made(QStringLiteral(
        "^\\d{8}-\\d{6}(?:-\\d+bpm)?-([A-G][A-Za-z0-9#-]*?)(?:-instrumental)?(?:_\\d+)?\\.mp3$"));
    const QRegularExpressionMatch match = made.match(fileName);
    if (match.hasMatch())
        return QString(match.captured(1)).replace('-', ' ');

    static const QRegularExpression loose(
        QStringLiteral("(?:^|[-_\\s])([A-G][#b]?)[-_\\s]+(major|minor|maj|min)(?=$|[-_.\\s])"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch looseMatch = loose.match(fileName);
    if (!looseMatch.hasMatch())
        return {};
    QString key = looseMatch.captured(1);
    if (key.isEmpty())
        return {};
    key[0] = key.at(0).toUpper();
    const QString mode = looseMatch.captured(2).toLower();
    return key + ' ' + (mode.startsWith(QLatin1String("maj")) ? QStringLiteral("major") : QStringLiteral("minor"));
}

bool hasRecipe(const QJsonObject &sidecar) {
    const QJsonObject recipe = sidecar.value(QStringLiteral("recipe")).toObject();
    return !recipe.isEmpty() && recipe.contains(QStringLiteral("audio_codes"));
}

} // namespace

Playlists::Playlists(const QString &musicFolder, QObject *parent) : QObject(parent) {
    QString folder = musicFolder;
    if (folder.isEmpty())
        folder = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (folder.isEmpty())
        folder = QDir::homePath() + "/Music";
    m_musicFolder = QDir::cleanPath(QDir(folder).absolutePath());
    m_playlistsDir = m_musicFolder + "/Playlists";
    reload();
}

QVariantList Playlists::items() const {
    QVariantList result;

    const Playlist *favoritesPlaylist = nullptr;
    QList<const Playlist *> custom;
    for (const Playlist &playlist : m_playlists) {
        if (playlist.id == favorites)
            favoritesPlaylist = &playlist;
        else
            custom << &playlist;
    }

    QVariantMap first;
    first.insert(QStringLiteral("id"), favorites);
    first.insert(QStringLiteral("name"), QStringLiteral("Favorites"));
    first.insert(QStringLiteral("count"), favoritesPlaylist ? static_cast<int>(favoritesPlaylist->entries.size()) : 0);
    first.insert(QStringLiteral("isFavorites"), true);
    first.insert(QStringLiteral("path"), m_playlistsDir + '/' + favorites + ".m3u8");
    result << first;

    std::sort(custom.begin(), custom.end(), [](const Playlist *left, const Playlist *right) {
        const int compared = QString::compare(left->name, right->name, Qt::CaseInsensitive);
        return compared == 0 ? left->id < right->id : compared < 0;
    });

    for (const Playlist *playlist : custom) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), playlist->id);
        item.insert(QStringLiteral("name"), playlist->name);
        item.insert(QStringLiteral("count"), static_cast<int>(playlist->entries.size()));
        item.insert(QStringLiteral("isFavorites"), false);
        item.insert(QStringLiteral("path"), playlist->filePath);
        result << item;
    }
    return result;
}

QVariantList Playlists::tracks(const QString &id) const {
    QVariantList result;
    const int index = findIndex(id);
    if (index < 0)
        return result;

    for (const Entry &entry : m_playlists.at(index).entries) {
        const QJsonObject sidecar = sidecarJson(entry.path);
        const QString fileName = QFileInfo(entry.path).fileName();

        QString title = stringOf(sidecar, QStringLiteral("title"));
        if (title.isEmpty())
            title = entry.title;
        if (title.isEmpty())
            title = QFileInfo(entry.path).completeBaseName();

        const int sidecarBpm = integerOf(sidecar, QStringLiteral("bpm"));
        const QString sidecarKey = sidecar.value(QStringLiteral("key")).toString();

        QVariantMap track;
        track.insert(QStringLiteral("path"), entry.path);
        track.insert(QStringLiteral("title"), title);
        track.insert(QStringLiteral("titleEn"), stringOf(sidecar, QStringLiteral("title_en"), QStringLiteral("titleEn")));
        track.insert(QStringLiteral("titleJa"), stringOf(sidecar, QStringLiteral("title_ja"), QStringLiteral("titleJa")));
        track.insert(QStringLiteral("genre"), sidecar.value(QStringLiteral("genre")).toString());
        track.insert(QStringLiteral("bpm"), sidecarBpm > 0 ? sidecarBpm : bpmFromFileName(fileName));
        track.insert(QStringLiteral("key"),
                     sidecarKey.isEmpty() ? keyFromFileName(fileName) : sidecarKey);
        track.insert(QStringLiteral("hasRecipe"), hasRecipe(sidecar));
        track.insert(QStringLiteral("exists"), QFileInfo(entry.path).isFile());
        result << track;
    }
    return result;
}

QString Playlists::create(const QString &name) {
    const QString displayName = name.trimmed();
    if (displayName.isEmpty())
        return {};

    const QString base = slugFor(displayName);
    QString id = base;
    for (int suffix = 2; findIndex(id) >= 0 || QFileInfo::exists(m_playlistsDir + '/' + id + ".m3u8"); ++suffix)
        id = base + '-' + QString::number(suffix);

    Playlist playlist;
    playlist.id = id;
    playlist.name = displayName;
    playlist.filePath = m_playlistsDir + '/' + id + ".m3u8";
    if (!save(playlist))
        return {};

    m_playlists << playlist;
    emit changed();
    return id;
}

bool Playlists::remove(const QString &id) {
    if (id == favorites || !isValidId(id))
        return false;
    const int index = findIndex(id);
    if (index < 0)
        return false;

    const Playlist playlist = m_playlists.at(index);
    if (QFileInfo::exists(playlist.filePath) && !QFile::remove(playlist.filePath))
        return false;

    m_playlists.removeAt(index);
    emit changed();
    return true;
}

bool Playlists::rename(const QString &id, const QString &newName) {
    if (id == favorites || !isValidId(id))
        return false;
    const QString displayName = newName.trimmed();
    if (displayName.isEmpty())
        return false;

    const int index = findIndex(id);
    if (index < 0)
        return false;

    Playlist &playlist = m_playlists[index];
    const QString previous = playlist.name;
    playlist.name = displayName;
    if (!save(playlist)) {
        playlist.name = previous;
        return false;
    }

    emit changed();
    return true;
}

bool Playlists::addTrack(const QString &id, const QString &mp3Path, const QString &title, int durationSeconds) {
    const int index = findIndex(id);
    if (index < 0)
        return false;
    const QString path = normalizeTrackPath(mp3Path);
    if (path.isEmpty())
        return false;

    Playlist &playlist = m_playlists[index];
    for (const Entry &entry : playlist.entries)
        if (normalizeTrackPath(entry.path) == path)
            return false;

    Entry entry;
    entry.path = path;
    entry.title = title.trimmed().isEmpty() ? QFileInfo(path).completeBaseName() : title.trimmed();
    entry.duration = durationSeconds > 0 ? durationSeconds : 180;
    playlist.entries << entry;

    if (!save(playlist)) {
        playlist.entries.removeLast();
        return false;
    }

    emit changed();
    return true;
}

bool Playlists::removeTrack(const QString &id, const QString &mp3Path) {
    const int index = findIndex(id);
    const QString path = normalizeTrackPath(mp3Path);
    if (index < 0 || path.isEmpty())
        return false;

    Playlist &playlist = m_playlists[index];
    const QList<Entry> previous = playlist.entries;
    QList<Entry> kept;
    bool removed = false;
    for (const Entry &entry : previous) {
        if (normalizeTrackPath(entry.path) == path)
            removed = true;
        else
            kept << entry;
    }
    if (!removed)
        return false;

    playlist.entries = kept;
    if (!save(playlist)) {
        playlist.entries = previous;
        return false;
    }

    emit changed();
    return true;
}

bool Playlists::toggleTrack(const QString &id, const QString &mp3Path, const QString &title, int durationSeconds) {
    if (contains(id, mp3Path))
        return removeTrack(id, mp3Path);
    return addTrack(id, mp3Path, title, durationSeconds);
}

bool Playlists::toggleFavorite(const QString &mp3Path, const QString &title, int durationSeconds) {
    return toggleTrack(favorites, mp3Path, title, durationSeconds);
}

bool Playlists::contains(const QString &id, const QString &mp3Path) const {
    const int index = findIndex(id);
    if (index < 0)
        return false;
    const QString path = normalizeTrackPath(mp3Path);
    if (path.isEmpty())
        return false;
    for (const Entry &entry : m_playlists.at(index).entries)
        if (normalizeTrackPath(entry.path) == path)
            return true;
    return false;
}

bool Playlists::isFavorite(const QString &mp3Path) const { return contains(favorites, mp3Path); }

QStringList Playlists::playlistsForTrack(const QString &mp3Path) const {
    QStringList found;
    for (const QVariant &value : items()) {
        const QString id = value.toMap().value(QStringLiteral("id")).toString();
        if (contains(id, mp3Path))
            found << id;
    }
    return found;
}

QString Playlists::nameOf(const QString &id) const {
    if (id == favorites)
        return QStringLiteral("Favorites");
    const int index = findIndex(id);
    return index < 0 ? QString() : m_playlists.at(index).name;
}

QStringList Playlists::trackPaths(const QString &id) const {
    QStringList paths;
    const int index = findIndex(id);
    if (index < 0)
        return paths;
    for (const Entry &entry : m_playlists.at(index).entries)
        paths << entry.path;
    return paths;
}

void Playlists::reload() {
    m_playlists.clear();

    Playlist favoritesPlaylist;
    favoritesPlaylist.id = favorites;
    favoritesPlaylist.name = QStringLiteral("Favorites");
    favoritesPlaylist.filePath = m_playlistsDir + '/' + favorites + ".m3u8";
    QFile favoritesFile(favoritesPlaylist.filePath);
    if (favoritesFile.open(QIODevice::ReadOnly)) {
        const ParsedM3u8 parsed = parseM3u8(favoritesFile.readAll(), favorites, m_playlistsDir);
        favoritesPlaylist.entries = parsed.entries;
    }
    m_playlists << favoritesPlaylist;

    const QDir folder(m_playlistsDir);
    const QStringList files =
        folder.entryList({QStringLiteral("*.m3u8")}, QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase);
    for (const QString &fileName : files) {
        const QString id = QFileInfo(fileName).completeBaseName();
        if (id == favorites || !isValidId(id))
            continue;

        QFile file(folder.filePath(fileName));
        if (!file.open(QIODevice::ReadOnly))
            continue;

        const ParsedM3u8 parsed = parseM3u8(file.readAll(), id, m_playlistsDir);
        Playlist playlist;
        playlist.id = id;
        playlist.name = parsed.name.isEmpty() ? id : parsed.name;
        playlist.filePath = folder.filePath(fileName);
        playlist.entries = parsed.entries;
        m_playlists << playlist;
    }

    emit changed();
}

QString Playlists::slugFor(const QString &name) {
    // Decomposed accents lose their marks, so "Café" becomes "cafe" rather
    // than losing the letter; anything else that isn't a letter or digit is
    // a hyphen, and runs of them collapse.
    QString plain = name.normalized(QString::NormalizationForm_KD).toLower();
    static const QRegularExpression unfit(QStringLiteral("[^a-z0-9]+"));
    plain.replace(unfit, QStringLiteral("-"));

    while (plain.startsWith('-'))
        plain.remove(0, 1);
    while (plain.endsWith('-'))
        plain.chop(1);

    constexpr int longest = 64;
    if (plain.size() > longest) {
        plain.truncate(longest);
        while (plain.endsWith('-'))
            plain.chop(1);
    }

    return plain.isEmpty() ? QStringLiteral("playlist") : plain;
}

bool Playlists::isValidId(const QString &id) {
    // No separators, no parent-directory hops, and no id that a file name
    // would have to reinterpret.
    if (id.isEmpty() || id.size() > 128 || id.contains(QLatin1String("..")) || id.contains('/') || id.contains('\\'))
        return false;
    static const QRegularExpression allowed(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]*$"));
    return allowed.match(id).hasMatch();
}

QByteArray Playlists::serializeM3u8(const QString &displayName, const QList<Entry> &entries,
                                    const QString &playlistsDir, const QString &musicFolder) {
    const QString root = QDir::cleanPath(musicFolder);
    const QDir base(playlistsDir);

    QString text;
    text += QStringLiteral("#EXTM3U\n");
    text += QStringLiteral("#PLAYLIST:") + oneLine(displayName) + '\n';

    for (const Entry &entry : entries) {
        if (entry.path.isEmpty())
            continue;

        QString path = QDir::cleanPath(entry.path);
        if (!QDir::isAbsolutePath(path))
            path = QDir::cleanPath(QDir(root).filePath(path));

        QString written = path;
        if (underFolder(root, path)) {
            const QString relative = base.relativeFilePath(path);
            if (!relative.isEmpty())
                written = relative;
        }

        const int duration = entry.duration > 0 ? entry.duration : 180;
        const QString title = entry.title.trimmed().isEmpty() ? QFileInfo(path).completeBaseName() : entry.title;
        text += QStringLiteral("#EXTINF:") + QString::number(duration) + ',' + oneLine(title) + '\n';
        text += oneLine(written) + '\n';
    }

    return text.toUtf8();
}

Playlists::ParsedM3u8 Playlists::parseM3u8(const QByteArray &bytes, const QString &fallbackName,
                                           const QString &playlistsDir) {
    ParsedM3u8 parsed;
    QString text = QString::fromUtf8(bytes);
    if (!text.isEmpty() && text.front() == QChar(0xfeff))
        text.remove(0, 1);

    const QDir base(playlistsDir);
    bool haveTag = false;
    int duration = 180;
    QString title;

    for (QString line : text.split('\n')) {
        if (line.endsWith('\r'))
            line.chop(1);
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty())
            continue;

        if (trimmed.startsWith('#')) {
            if (trimmed.startsWith(QStringLiteral("#PLAYLIST:"), Qt::CaseInsensitive)) {
                const QString name = trimmed.mid(10).trimmed();
                if (!name.isEmpty())
                    parsed.name = name;
            } else if (trimmed.startsWith(QStringLiteral("#EXTINF:"), Qt::CaseInsensitive)) {
                const QString rest = trimmed.mid(8);
                const qsizetype comma = rest.indexOf(',');
                duration = durationOf(comma >= 0 ? rest.left(comma) : rest);
                title = comma >= 0 ? rest.mid(comma + 1).trimmed() : QString();
                haveTag = true;
            }
            continue;
        }

        QString path = trimmed;
        if (!QDir::isAbsolutePath(path))
            path = base.filePath(path);
        path = QDir::cleanPath(path);
        if (path.isEmpty())
            continue;

        Entry entry;
        entry.path = path;
        entry.duration = haveTag ? duration : 180;
        entry.title = haveTag && !title.isEmpty() ? title : QFileInfo(path).completeBaseName();
        parsed.entries << entry;

        haveTag = false;
        duration = 180;
        title.clear();
    }

    if (parsed.name.isEmpty())
        parsed.name = fallbackName.trimmed();
    return parsed;
}

bool Playlists::save(const Playlist &playlist) {
    if (!isValidId(playlist.id) || playlist.filePath.isEmpty())
        return false;
    if (!QDir().mkpath(m_playlistsDir))
        return false;

    QSaveFile file(playlist.filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;

    const QByteArray bytes = serializeM3u8(playlist.name, playlist.entries, m_playlistsDir, m_musicFolder);
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

QString Playlists::normalizeTrackPath(const QString &mp3Path) const {
    QString path = mp3Path.trimmed();
    if (path.isEmpty())
        return {};
    if (path.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive))
        path = QUrl(path).toLocalFile();
    if (path.isEmpty())
        return {};
    if (!QDir::isAbsolutePath(path))
        path = QDir(m_musicFolder).filePath(path);
    return QDir::cleanPath(path);
}

int Playlists::findIndex(const QString &id) const {
    if (id.isEmpty())
        return -1;
    for (int index = 0; index < m_playlists.size(); ++index)
        if (m_playlists.at(index).id == id)
            return index;
    return -1;
}
