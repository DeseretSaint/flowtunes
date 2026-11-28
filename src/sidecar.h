#pragma once

#include <QJsonObject>
#include <QString>

// What Flowtunes remembers about a track beside it, in `<stem>.json` next to
// `<stem>.mp3`: the names it goes by, how it sounds, and the recipe ACE-Step
// answered with, so it can be made again exactly without a model guessing.
// A sidecar is written whole, never half.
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

// The sidecar beside an mp3, its suffix swapped for ".json" whatever the
// suffix's case; empty for a path that isn't an mp3.
QString pathFor(const QString &mp3Path);
// The sidecar's fields; an empty Data when it's missing, unreadable, or not
// the JSON object we write.
Data read(const QString &mp3Path);
// Replaces the sidecar whole, atomically, and says whether it could.
bool write(const QString &mp3Path, const Data &data);
// Merges these fields into the sidecar as it stands, keeping its recipe and
// every field the patch doesn't name, and creating one at version 1 when
// there's none to merge into. False when it can't be written.
bool updateFields(const QString &mp3Path, const QJsonObject &patch);
QJsonObject toJson(const Data &data);
Data fromJson(const QJsonObject &obj);

} // namespace Sidecar
