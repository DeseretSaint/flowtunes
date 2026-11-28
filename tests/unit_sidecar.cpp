#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include <sys/stat.h>

#include "sidecar.h"

namespace {

// The facts Flowtunes keeps about one sung J-Pop tune, with the whole recipe
// ACE-Step answered with.
Sidecar::Data fullSidecar() {
    Sidecar::Data data;
    data.genre = "jpop";
    data.title = "Yoake no Kisha";
    data.titleJa = "夜明けの汽車";
    data.titleEn = "The Train Before Dawn";
    data.bpm = 92;
    data.key = "F major";
    data.sung = true;
    data.vocalLanguage = "ja";
    data.lyrics = "Yoake no kisha ni yurarete\nMado no soto wa shiroi machi";
    data.lyricsJa = "夜明けの汽車に揺られて\n窓の外は白い街";
    data.created = "2026-11-28T16:05:00Z";

    QJsonObject meta;
    meta["model"] = "ace-step-1.5";
    meta["steps"] = 32;

    QJsonArray tags;
    tags.append("jpop");
    tags.append("chill");

    data.recipe["caption"] = "chill J-pop song, expressive Japanese female vocals, warm R&B-tinged chords";
    data.recipe["lyrics"] = "[Verse]\nYoake no kisha ni yurarete";
    data.recipe["audio_codes"] = "<|audio_start|>1,2,3,4,5<|audio_end|>";
    data.recipe["seed"] = 4815162342.0;
    data.recipe["lm_seed"] = 1234567890123.0;
    data.recipe["bpm"] = 92;
    data.recipe["keyscale"] = "F major";
    data.recipe["duration"] = 154.5;
    data.recipe["timesignature"] = "4";
    data.recipe["vocal_language"] = "ja";
    data.recipe["solver"] = "euler";
    data.recipe["lm_mode"] = "thinking";
    data.recipe["output_format"] = "mp3";
    data.recipe["task_type"] = "text2music";
    data.recipe["meta"] = meta;
    data.recipe["tags"] = tags;
    return data;
}

// Every field a sidecar keeps, compared one at a time so a difference names
// the field it is in.
void verifySame(const Sidecar::Data &actual, const Sidecar::Data &expected) {
    QCOMPARE(actual.version, expected.version);
    QCOMPARE(actual.genre, expected.genre);
    QCOMPARE(actual.title, expected.title);
    QCOMPARE(actual.titleJa, expected.titleJa);
    QCOMPARE(actual.titleEn, expected.titleEn);
    QCOMPARE(actual.bpm, expected.bpm);
    QCOMPARE(actual.key, expected.key);
    QCOMPARE(actual.sung, expected.sung);
    QCOMPARE(actual.vocalLanguage, expected.vocalLanguage);
    QCOMPARE(actual.lyrics, expected.lyrics);
    QCOMPARE(actual.lyricsJa, expected.lyricsJa);
    QCOMPARE(actual.created, expected.created);
    QCOMPARE(QJsonDocument(actual.recipe).toJson(QJsonDocument::Compact),
             QJsonDocument(expected.recipe).toJson(QJsonDocument::Compact));
}

QString makeTrack(const QTemporaryDir &folder, const QString &name = QStringLiteral("song.mp3")) {
    const QString path = folder.filePath(name);
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write("ID3");
    return path;
}

QByteArray contents(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeRaw(const QString &path, const QByteArray &bytes) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

QJsonObject jsonAt(const QString &path) { return QJsonDocument::fromJson(contents(path)).object(); }

// A file's inode, so a test can tell a whole new file put in place from the
// old one truncated and written over.
quint64 inodeOf(const QString &path) {
    struct stat info {};
    return ::stat(QFile::encodeName(path).constData(), &info) == 0 ? quint64(info.st_ino) : 0;
}

// Puts a folder's permissions back however a test leaves it.
struct RestorePermissions {
    QString path;
    QFileDevice::Permissions permissions;
    ~RestorePermissions() { QFile::setPermissions(path, permissions); }
};

} // namespace

class UnitSidecar : public QObject {
    Q_OBJECT

private slots:
    void everyMp3HasItsSidecarBesideIt();
    void theMp3SuffixIsReadWhateverItsCase();
    void aPathThatIsNoMp3HasNoSidecar();
    void aMissingOrUnreadableSidecarReadsAsEmpty();
    void aSidecarWrittenToDiskReadsBackWhole();
    void aSidecarKeepsItsWholeRecipe();
    void convertingToJsonAndBackKeepsEveryField();
    void writingASidecarReplacesTheOneBeforeIt();
    void aSidecarIsOnlyARecipeOnceItHasAudioCodes();
    void anEmptySidecarSaysSo();
    void anyFieldAtAllMakesASidecarNotEmpty();
    void aWriteThatCannotFinishLeavesTheSidecarItFound();
    void aWritePutsANewFileInPlaceRatherThanTruncatingTheOldOne();
    void writingWhereThereIsNoFolderFails();
    void aPathThatIsNoMp3IsNeitherWrittenNorUpdated();
    void updateFieldsMergesWithoutClobbering();
    void updateFieldsCreatesAVersionOneSidecar();
    void updateFieldsKeepsTheVersionItFinds();
    void updateFieldsStartsOverFromABrokenSidecar();
    void jsonOfTheWrongShapeReadsAsItsDefaults();
    void unknownFieldsAreIgnoredButTheRecipeIsKeptWhole();
};

void UnitSidecar::everyMp3HasItsSidecarBesideIt() {
    QCOMPARE(Sidecar::pathFor("/home/me/Music/J-Pop/Yoake no Kisha.mp3"),
             QString("/home/me/Music/J-Pop/Yoake no Kisha.json"));
    QCOMPARE(Sidecar::pathFor("/home/me/Music/J-Pop/夜明けの汽車.mp3"), QString("/home/me/Music/J-Pop/夜明けの汽車.json"));
    QCOMPARE(Sidecar::pathFor("/home/me/Music/a.b.mp3"), QString("/home/me/Music/a.b.json"));
    QCOMPARE(Sidecar::pathFor("song.mp3"), QString("song.json"));
}

void UnitSidecar::theMp3SuffixIsReadWhateverItsCase() {
    QCOMPARE(Sidecar::pathFor("song.MP3"), QString("song.json"));
    QCOMPARE(Sidecar::pathFor("/music/Song.Mp3"), QString("/music/Song.json"));
    QCOMPARE(Sidecar::pathFor("SONG.mP3"), QString("SONG.json"));
}

void UnitSidecar::aPathThatIsNoMp3HasNoSidecar() {
    QCOMPARE(Sidecar::pathFor(QString()), QString());
    QCOMPARE(Sidecar::pathFor("/home/me/Music/song.wav"), QString());
    QCOMPARE(Sidecar::pathFor("/home/me/Music/song"), QString());
    QCOMPARE(Sidecar::pathFor("/home/me/Music/song.mp3.bak"), QString());
    QCOMPARE(Sidecar::pathFor("/home/me/Music/song.MP3 "), QString());
    QCOMPARE(Sidecar::pathFor(".mp3"), QString());
}

void UnitSidecar::aMissingOrUnreadableSidecarReadsAsEmpty() {
    QTemporaryDir folder;
    const QString track = makeTrack(folder);

    const Sidecar::Data missing = Sidecar::read(track);
    QVERIFY(missing.isEmpty());
    QCOMPARE(missing.version, 1);
    QCOMPARE(missing.bpm, 0);
    QVERIFY(!missing.sung);
    QVERIFY(!missing.hasRecipe());
    QVERIFY(Sidecar::read(folder.filePath("no-such-track.mp3")).isEmpty());
    QVERIFY(Sidecar::read(folder.filePath("song.wav")).isEmpty());
    QVERIFY(Sidecar::read(QString()).isEmpty());
    QVERIFY(QDir(folder.path()).mkdir("a-folder.mp3"));
    QVERIFY(Sidecar::read(folder.filePath("a-folder.mp3")).isEmpty());

    // A half-written file, something that isn't JSON at all, JSON that isn't
    // an object, and an object that says none of the things a sidecar says.
    const QString sidecar = Sidecar::pathFor(track);
    const QList<QByteArray> unreadable{
        QByteArray(),
        QByteArray(R"({"version": 1, "title": "half a sidecar)"),
        QByteArray("not json at all"),
        QByteArray("[]"),
        QByteArray("null"),
        QByteArray("\"just a string\""),
        QByteArray("{}"),
        QByteArray(R"({"hello": "world"})"),
    };
    for (const QByteArray &bytes : unreadable) {
        QVERIFY(writeRaw(sidecar, bytes));
        QVERIFY(Sidecar::read(track).isEmpty());
    }
}

void UnitSidecar::aSidecarWrittenToDiskReadsBackWhole() {
    QTemporaryDir folder;
    const QString track = makeTrack(folder, "Yoake no Kisha.mp3");
    const Sidecar::Data written = fullSidecar();

    QVERIFY(Sidecar::write(track, written));
    const QString sidecar = folder.filePath("Yoake no Kisha.json");
    QVERIFY(QFileInfo::exists(sidecar));
    verifySame(Sidecar::read(track), written);

    const QJsonObject json = jsonAt(sidecar);
    QStringList keys = json.keys();
    keys.sort();
    QStringList expected{"version", "genre",  "title",         "title_ja", "title_en", "bpm",       "key",
                         "sung",    "vocal_language", "lyrics", "lyrics_ja", "created", "recipe"};
    expected.sort();
    QCOMPARE(keys, expected);

    QCOMPARE(json.value("version").toInt(), 1);
    QCOMPARE(json.value("genre").toString(), QString("jpop"));
    QCOMPARE(json.value("title").toString(), written.title);
    QCOMPARE(json.value("title_ja").toString(), written.titleJa);
    QCOMPARE(json.value("title_en").toString(), written.titleEn);
    QCOMPARE(json.value("bpm").toInt(), 92);
    QCOMPARE(json.value("key").toString(), QString("F major"));
    QCOMPARE(json.value("sung").toBool(), true);
    QCOMPARE(json.value("vocal_language").toString(), QString("ja"));
    QCOMPARE(json.value("lyrics").toString(), written.lyrics);
    QCOMPARE(json.value("lyrics_ja").toString(), written.lyricsJa);
    QCOMPARE(json.value("created").toString(), written.created);
    QCOMPARE(QJsonDocument(json.value("recipe").toObject()).toJson(QJsonDocument::Compact),
             QJsonDocument(written.recipe).toJson(QJsonDocument::Compact));
}

void UnitSidecar::aSidecarKeepsItsWholeRecipe() {
    QTemporaryDir folder;
    const QString track = makeTrack(folder);
    QVERIFY(Sidecar::write(track, fullSidecar()));

    const Sidecar::Data read = Sidecar::read(track);
    QVERIFY(read.hasRecipe());
    QCOMPARE(read.recipe.value("caption").toString(), QString("chill J-pop song, expressive Japanese female vocals, "
                                                              "warm R&B-tinged chords"));
    QCOMPARE(read.recipe.value("audio_codes").toString(), QString("<|audio_start|>1,2,3,4,5<|audio_end|>"));
    QCOMPARE(read.recipe.value("seed").toDouble(), 4815162342.0);
    QCOMPARE(read.recipe.value("lm_seed").toDouble(), 1234567890123.0);
    QCOMPARE(read.recipe.value("duration").toDouble(), 154.5);
    QCOMPARE(read.recipe.value("timesignature").toString(), QString("4"));
    QCOMPARE(read.recipe.value("task_type").toString(), QString("text2music"));
    QCOMPARE(read.recipe.value("meta").toObject().value("model").toString(), QString("ace-step-1.5"));
    QCOMPARE(read.recipe.value("meta").toObject().value("steps").toInt(), 32);
    QCOMPARE(int(read.recipe.value("tags").toArray().size()), 2);

    // The recipe is the whole song object, exactly as ACE-Step answered it.
    QCOMPARE(QJsonDocument(read.recipe).toJson(QJsonDocument::Compact),
             QJsonDocument(fullSidecar().recipe).toJson(QJsonDocument::Compact));
}

void UnitSidecar::convertingToJsonAndBackKeepsEveryField() {
    const Sidecar::Data before = fullSidecar();
    verifySame(Sidecar::fromJson(Sidecar::toJson(before)), before);
}

void UnitSidecar::writingASidecarReplacesTheOneBeforeIt() {
    QTemporaryDir folder;
    const QString track = makeTrack(folder);
    QVERIFY(Sidecar::write(track, fullSidecar()));

    Sidecar::Data slim;
    slim.title = "Only This";
    QVERIFY(Sidecar::write(track, slim));

    verifySame(Sidecar::read(track), slim);
    const QJsonObject json = jsonAt(Sidecar::pathFor(track));
    QCOMPARE(json.value("title").toString(), QString("Only This"));
    QVERIFY(json.value("title_ja").toString().isEmpty());
    QVERIFY(json.value("recipe").toObject().isEmpty());
    // The schema's fields stay, at their defaults, rather than disappearing.
    QVERIFY(json.contains("recipe"));
    QVERIFY(json.contains("vocal_language"));
    QCOMPARE(json.value("version").toInt(), 1);
}

void UnitSidecar::aSidecarIsOnlyARecipeOnceItHasAudioCodes() {
    Sidecar::Data data;
    QVERIFY(!data.hasRecipe());
    data.recipe["seed"] = 7;
    QVERIFY(!data.hasRecipe());
    // What counts is the key being there for /synth to post back; the frozen
    // contract asks for the audio codes, not for them to be non-empty.
    data.recipe["audio_codes"] = "";
    QVERIFY(data.hasRecipe());
    data.recipe["audio_codes"] = "<|audio_start|>1,2,3<|audio_end|>";
    QVERIFY(data.hasRecipe());
}

void UnitSidecar::anEmptySidecarSaysSo() {
    QVERIFY(Sidecar::Data().isEmpty());

    // The schema version alone isn't content.
    Sidecar::Data versioned;
    versioned.version = 2;
    QVERIFY(versioned.isEmpty());

    QTemporaryDir folder;
    const QString track = makeTrack(folder);
    QVERIFY(Sidecar::read(track).isEmpty());
    QVERIFY(writeRaw(Sidecar::pathFor(track), R"({"version": 1})"));
    QVERIFY(Sidecar::read(track).isEmpty());
    QVERIFY(writeRaw(Sidecar::pathFor(track), R"({"version": 1, "title": "", "bpm": 0, "sung": false})"));
    QVERIFY(Sidecar::read(track).isEmpty());
}

void UnitSidecar::anyFieldAtAllMakesASidecarNotEmpty() {
    const auto filled = [](auto change) {
        Sidecar::Data data;
        change(data);
        return data;
    };
    const QList<Sidecar::Data> sides{
        filled([](Sidecar::Data &d) { d.genre = "jpop"; }),
        filled([](Sidecar::Data &d) { d.title = "Yoake no Kisha"; }),
        filled([](Sidecar::Data &d) { d.titleJa = "夜明けの汽車"; }),
        filled([](Sidecar::Data &d) { d.titleEn = "The Train Before Dawn"; }),
        filled([](Sidecar::Data &d) { d.bpm = 92; }),
        filled([](Sidecar::Data &d) { d.key = "F major"; }),
        filled([](Sidecar::Data &d) { d.sung = true; }),
        filled([](Sidecar::Data &d) { d.vocalLanguage = "ja"; }),
        filled([](Sidecar::Data &d) { d.lyrics = "la la la"; }),
        filled([](Sidecar::Data &d) { d.lyricsJa = "ラララ"; }),
        filled([](Sidecar::Data &d) { d.created = "2026-11-28T16:05:00Z"; }),
        filled([](Sidecar::Data &d) { d.recipe["seed"] = 1; }),
    };
    for (const Sidecar::Data &side : sides)
        QVERIFY2(!side.isEmpty(), "one field is already something to keep");
}

void UnitSidecar::aWriteThatCannotFinishLeavesTheSidecarItFound() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    const QString track = makeTrack(folder);
    Sidecar::Data before = fullSidecar();
    before.title = "Before";
    QVERIFY(Sidecar::write(track, before));

    const QString sidecar = Sidecar::pathFor(track);
    const QByteArray bytes = contents(sidecar);
    {
        RestorePermissions restore{folder.path(), QFile::permissions(folder.path())};
        if (!QFile::setPermissions(folder.path(), QFileDevice::ReadOwner | QFileDevice::ExeOwner))
            QSKIP("This filesystem won't let a folder be made read-only.");

        QFile probe(folder.filePath("probe"));
        if (probe.open(QIODevice::WriteOnly)) {
            probe.close();
            probe.remove();
            QSKIP("The folder stays writable, so a write can't be made to fail.");
        }

        Sidecar::Data after = before;
        after.title = "After";
        QVERIFY(!Sidecar::write(track, after));
    }

    // Nothing of the new sidecar reached the old one, and no half-written
    // file was left behind.
    QCOMPARE(contents(sidecar), bytes);
    QCOMPARE(Sidecar::read(track).title, QString("Before"));
    QStringList names = QDir(folder.path()).entryList(QDir::Files | QDir::Hidden | QDir::System);
    names.sort();
    const QStringList expected{"song.json", "song.mp3"};
    QCOMPARE(names, expected);
}

void UnitSidecar::aWritePutsANewFileInPlaceRatherThanTruncatingTheOldOne() {
    QTemporaryDir folder;
    const QString track = makeTrack(folder);
    QVERIFY(Sidecar::write(track, fullSidecar()));
    const QString sidecar = Sidecar::pathFor(track);
    const quint64 first = inodeOf(sidecar);
    QVERIFY(first != 0);

    Sidecar::Data second;
    second.title = "Second";
    QVERIFY(Sidecar::write(track, second));

    // QSaveFile writes a fresh file and renames it over the old one; it never
    // truncates the old file in place, which is what would leave a reader
    // holding half a sidecar if a write stopped early.
    const quint64 after = inodeOf(sidecar);
    QVERIFY(after != 0);
    QVERIFY(after != first);
    QCOMPARE(Sidecar::read(track).title, QString("Second"));
}

void UnitSidecar::writingWhereThereIsNoFolderFails() {
    QTemporaryDir folder;
    const QString track = folder.filePath("missing/song.mp3");
    QJsonObject patch;
    patch["title_en"] = "Nowhere";

    QVERIFY(!Sidecar::write(track, fullSidecar()));
    QVERIFY(!Sidecar::updateFields(track, patch));
    QVERIFY(!QFileInfo::exists(folder.filePath("missing/song.json")));
    QVERIFY(Sidecar::read(track).isEmpty());
}

void UnitSidecar::aPathThatIsNoMp3IsNeitherWrittenNorUpdated() {
    QTemporaryDir folder;
    const QString wav = folder.filePath("song.wav");
    QVERIFY(writeRaw(wav, "sound"));
    QJsonObject patch;
    patch["title_en"] = "No Sidecar Here";

    QVERIFY(!Sidecar::write(wav, fullSidecar()));
    QVERIFY(!Sidecar::updateFields(wav, patch));
    QVERIFY(!QFileInfo::exists(folder.filePath("song.json")));

    QVERIFY(!Sidecar::write(QString(), fullSidecar()));
    QVERIFY(!Sidecar::updateFields(QString(), patch));
}

void UnitSidecar::updateFieldsMergesWithoutClobbering() {
    QTemporaryDir folder;
    const QString track = makeTrack(folder);
    const Sidecar::Data before = fullSidecar();
    QVERIFY(Sidecar::write(track, before));

    // Something newer than us wrote a field we don't know about; a merge
    // must leave it alone too.
    const QString sidecar = Sidecar::pathFor(track);
    QJsonObject raw = jsonAt(sidecar);
    raw["tomorrow"] = "kept";
    QVERIFY(writeRaw(sidecar, QJsonDocument(raw).toJson(QJsonDocument::Indented)));

    QJsonObject patch;
    patch["title_en"] = "The Train at Dawn";
    patch["bpm"] = 96;
    QVERIFY(Sidecar::updateFields(track, patch));

    Sidecar::Data expected = before;
    expected.titleEn = "The Train at Dawn";
    expected.bpm = 96;
    verifySame(Sidecar::read(track), expected);

    const QJsonObject merged = jsonAt(sidecar);
    QCOMPARE(merged.value("tomorrow").toString(), QString("kept"));
    QCOMPARE(merged.value("created").toString(), before.created);
    QCOMPARE(QJsonDocument(merged.value("recipe").toObject()).toJson(QJsonDocument::Compact),
             QJsonDocument(before.recipe).toJson(QJsonDocument::Compact));
    QCOMPARE(merged.value("version").toInt(), 1);
}

void UnitSidecar::updateFieldsCreatesAVersionOneSidecar() {
    QTemporaryDir folder;
    const QString track = makeTrack(folder);
    const QString sidecar = Sidecar::pathFor(track);
    QVERIFY(!QFileInfo::exists(sidecar));

    QJsonObject patch;
    patch["title_en"] = "A Song From Before";
    patch["genre"] = "jpop";
    QVERIFY(Sidecar::updateFields(track, patch));

    QVERIFY(QFileInfo::exists(sidecar));
    const QJsonObject json = jsonAt(sidecar);
    QCOMPARE(json.value("version").toInt(), 1);
    QCOMPARE(json.value("title_en").toString(), QString("A Song From Before"));

    const Sidecar::Data data = Sidecar::read(track);
    QVERIFY(!data.isEmpty());
    QCOMPARE(data.version, 1);
    QCOMPARE(data.titleEn, QString("A Song From Before"));
    QCOMPARE(data.genre, QString("jpop"));
    QVERIFY(data.title.isEmpty());
    QVERIFY(data.recipe.isEmpty());
}

void UnitSidecar::updateFieldsKeepsTheVersionItFinds() {
    QTemporaryDir folder;
    const QString track = makeTrack(folder);
    Sidecar::Data before = fullSidecar();
    before.version = 4;
    QVERIFY(Sidecar::write(track, before));

    QJsonObject patch;
    patch["title_en"] = "The Train at Dawn";
    // A patch is for fields; the schema's version is not one of them.
    patch["version"] = 9;
    QVERIFY(Sidecar::updateFields(track, patch));

    QCOMPARE(Sidecar::read(track).version, 4);
    QCOMPARE(jsonAt(Sidecar::pathFor(track)).value("version").toInt(), 4);
}

void UnitSidecar::updateFieldsStartsOverFromABrokenSidecar() {
    QTemporaryDir folder;
    const QString track = makeTrack(folder);
    const QString sidecar = Sidecar::pathFor(track);
    QVERIFY(writeRaw(sidecar, R"({"version": 1, "title": "half a sidecar)"));

    QJsonObject patch;
    patch["title_en"] = "Made Whole";
    QVERIFY(Sidecar::updateFields(track, patch));

    const QJsonObject json = jsonAt(sidecar);
    QCOMPARE(json.value("version").toInt(), 1);
    QCOMPARE(json.value("title_en").toString(), QString("Made Whole"));
    QVERIFY(json.value("title").toString().isEmpty());

    const Sidecar::Data data = Sidecar::read(track);
    QCOMPARE(data.version, 1);
    QCOMPARE(data.titleEn, QString("Made Whole"));
    QVERIFY(!data.isEmpty());
}

void UnitSidecar::jsonOfTheWrongShapeReadsAsItsDefaults() {
    QJsonObject odd;
    odd["version"] = "two";
    odd["genre"] = 7;
    odd["title"] = QJsonValue::Null;
    odd["bpm"] = "fast";
    odd["key"] = true;
    odd["sung"] = "yes";
    odd["vocal_language"] = QJsonArray{1};
    odd["lyrics"] = 4.5;
    odd["created"] = QJsonObject{};
    odd["recipe"] = QJsonArray{1, 2};

    const Sidecar::Data data = Sidecar::fromJson(odd);
    QCOMPARE(data.version, 1);
    QVERIFY(data.genre.isEmpty());
    QVERIFY(data.title.isEmpty());
    QCOMPARE(data.bpm, 0);
    QVERIFY(data.key.isEmpty());
    QVERIFY(!data.sung);
    QVERIFY(data.vocalLanguage.isEmpty());
    QVERIFY(data.lyrics.isEmpty());
    QVERIFY(data.created.isEmpty());
    QVERIFY(data.recipe.isEmpty());
    QVERIFY(data.isEmpty());

    QJsonObject zero;
    zero["version"] = 0;
    QCOMPARE(Sidecar::fromJson(zero).version, 1);
    QJsonObject negative;
    negative["version"] = -3;
    QCOMPARE(Sidecar::fromJson(negative).version, 1);
}

void UnitSidecar::unknownFieldsAreIgnoredButTheRecipeIsKeptWhole() {
    QJsonObject raw = Sidecar::toJson(fullSidecar());
    raw["future_field"] = "kept for another version";
    QJsonObject recipe = raw.value("recipe").toObject();
    recipe["future_recipe_field"] = 7;
    raw["recipe"] = recipe;

    // The recipe is opaque: it is the song object /synth is posted, so every
    // field in it is kept even one this version has never heard of.
    Sidecar::Data expected = fullSidecar();
    expected.recipe = recipe;
    verifySame(Sidecar::fromJson(raw), expected);
    QCOMPARE(Sidecar::fromJson(raw).recipe.value("future_recipe_field").toInt(), 7);

    // A top-level field we don't know is not part of the schema and is not
    // written back, so a sidecar is only ever the fields above.
    QTemporaryDir folder;
    const QString track = makeTrack(folder);
    QVERIFY(Sidecar::write(track, Sidecar::fromJson(raw)));
    const QJsonObject written = jsonAt(Sidecar::pathFor(track));
    QVERIFY(!written.contains("future_field"));
    QVERIFY(written.value("recipe").toObject().contains("future_recipe_field"));
}

QTEST_GUILESS_MAIN(UnitSidecar)

#include "unit_sidecar.moc"
