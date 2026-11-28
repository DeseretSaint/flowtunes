#include "sidecar.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

namespace {

// The sidecar as it sits on disk, or nothing when there isn't one to read.
QJsonObject readObject(const QString &path) {
    if (path.isEmpty())
        return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return {};
    return document.object();
}

// QSaveFile writes beside the sidecar and puts it in place with one rename,
// so a reader sees the old file or the new one and never half of either. Its
// direct-write fallback is off for the same reason: when the rename can't be
// done, no sidecar is better than a torn one.
bool writeObject(const QString &path, const QJsonObject &object) {
    if (path.isEmpty())
        return false;
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    const QByteArray bytes = QJsonDocument(object).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

// A version we can read, or the first one: a sidecar without a schema version
// is version 1, not version 0.
int versionOf(const QJsonValue &value) {
    const int version = value.toInt(1);
    return version > 0 ? version : 1;
}

} // namespace

namespace Sidecar {

bool Data::isEmpty() const {
    return genre.isEmpty() && title.isEmpty() && titleJa.isEmpty() && titleEn.isEmpty() && bpm == 0 && key.isEmpty()
        && vocalLanguage.isEmpty() && lyrics.isEmpty() && lyricsJa.isEmpty() && created.isEmpty() && !sung
        && recipe.isEmpty();
}

QString pathFor(const QString &mp3Path) {
    // ".mp3" is the suffix, whatever its case; a path ending in ".mp3.bak",
    // or one with no mp3 suffix at all, isn't a track and gets no sidecar.
    if (mp3Path.size() <= 4 || !mp3Path.endsWith(".mp3", Qt::CaseInsensitive))
        return {};
    return mp3Path.left(mp3Path.size() - 4) + ".json";
}

Data read(const QString &mp3Path) { return fromJson(readObject(pathFor(mp3Path))); }

bool write(const QString &mp3Path, const Data &data) { return writeObject(pathFor(mp3Path), toJson(data)); }

bool updateFields(const QString &mp3Path, const QJsonObject &patch) {
    const QString path = pathFor(mp3Path);
    if (path.isEmpty())
        return false;

    QJsonObject object = readObject(path);
    // The version belongs to the schema, not to the fields being patched, so
    // it stays what the sidecar had even when the patch names it. A file that
    // was missing or unreadable starts over at version 1.
    const int version = versionOf(object.value("version"));
    for (auto it = patch.begin(); it != patch.end(); ++it)
        object[it.key()] = it.value();
    object["version"] = version;
    return writeObject(path, object);
}

QJsonObject toJson(const Data &data) {
    QJsonObject object;
    object["version"] = data.version > 0 ? data.version : 1;
    object["genre"] = data.genre;
    object["title"] = data.title;
    object["title_ja"] = data.titleJa;
    object["title_en"] = data.titleEn;
    object["bpm"] = data.bpm;
    object["key"] = data.key;
    object["sung"] = data.sung;
    object["vocal_language"] = data.vocalLanguage;
    object["lyrics"] = data.lyrics;
    object["lyrics_ja"] = data.lyricsJa;
    object["created"] = data.created;
    object["recipe"] = data.recipe;
    return object;
}

Data fromJson(const QJsonObject &obj) {
    Data data;
    data.version = versionOf(obj.value("version"));
    data.genre = obj.value("genre").toString();
    data.title = obj.value("title").toString();
    data.titleJa = obj.value("title_ja").toString();
    data.titleEn = obj.value("title_en").toString();
    data.bpm = obj.value("bpm").toInt();
    data.key = obj.value("key").toString();
    data.sung = obj.value("sung").toBool();
    data.vocalLanguage = obj.value("vocal_language").toString();
    data.lyrics = obj.value("lyrics").toString();
    data.lyricsJa = obj.value("lyrics_ja").toString();
    data.created = obj.value("created").toString();
    data.recipe = obj.value("recipe").toObject();
    return data;
}

} // namespace Sidecar
