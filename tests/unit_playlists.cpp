#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantMap>
#include <QtTest>

#include "playlists.h"

namespace {

// A file of the sort a playlist points at; its bytes never matter here.
QString writeFile(const QString &path, const QByteArray &contents = QByteArray("ID3")) {
    const QDir parent = QFileInfo(path).absoluteDir();
    if (!parent.exists() && !QDir().mkpath(parent.absolutePath()))
        return {};
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return {};
    if (file.write(contents) != contents.size())
        return {};
    file.close();
    return path;
}

QString trackIn(const QString &root, const QString &relative) { return writeFile(root + "/" + relative); }

QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QVariantMap itemFor(const QVariantList &items, const QString &id) {
    for (const QVariant &value : items)
        if (value.toMap().value("id").toString() == id)
            return value.toMap();
    return {};
}

} // namespace

class TestPlaylists : public QObject {
    Q_OBJECT

private slots:
    void favoritesIsAlwaysFirstAndVirtual();
    void slugForStaysSafeAndReadable();
    void isValidIdRejectsTraversal();
    void serializeAndParseKeepUnicodeAndContainPaths();
    void parseSkipsMalformedAndBlankLines();
    void parseOfEmptyBytesUsesTheFallbackName();
    void createSlugsNamesAndKeepsIdsUnique();
    void createWithUnicodeNameKeepsTheDisplayName();
    void addTrackPreventsDuplicatesAndPersists();
    void addTrackWritesRelativeInsideAndAbsoluteOutside();
    void favoritesToggleAndSurviveReload();
    void removeRefusesFavoritesAndNeverDeletesTheMp3();
    void renameKeepsTheIdAndUpdatesTheDisplayName();
    void tracksEnrichFromSidecarAndFileName();
    void containsAndPlaylistsForTrackFollowItemsOrder();
    void removeTrackAndToggleTrack();
    void reloadPicksUpFilesWrittenElsewhere();
    void saveLeavesNoTemporaryFiles();
    void removingAPlaylistWhoseFileVanishedStillWorks();
};

void TestPlaylists::favoritesIsAlwaysFirstAndVirtual() {
    QTemporaryDir folder;
    QVERIFY(folder.isValid());
    Playlists lists(folder.path());

    const QVariantList items = lists.items();
    QCOMPARE(static_cast<int>(items.size()), 1);
    const QVariantMap favorites = items.first().toMap();
    QCOMPARE(favorites.value("id").toString(), QString("favorites"));
    QCOMPARE(favorites.value("name").toString(), QString("Favorites"));
    QCOMPARE(favorites.value("count").toInt(), 0);
    QVERIFY(favorites.value("isFavorites").toBool());
    QCOMPARE(favorites.value("path").toString(), lists.playlistsFolder() + "/favorites.m3u8");
    QCOMPARE(lists.nameOf("favorites"), QString("Favorites"));
    QVERIFY(lists.trackPaths("favorites").isEmpty());
    QVERIFY(lists.tracks("favorites").isEmpty());
    QVERIFY(!lists.isFavorite(folder.path() + "/nothing.mp3"));
}

void TestPlaylists::slugForStaysSafeAndReadable() {
    QCOMPARE(Playlists::slugFor("Night J-Pop"), QString("night-j-pop"));
    QCOMPARE(Playlists::slugFor("  Hello, World!  "), QString("hello-world"));
    QCOMPARE(Playlists::slugFor("Café Olé"), QString("cafe-ole"));
    QCOMPARE(Playlists::slugFor("日本語"), QString("playlist"));
    QCOMPARE(Playlists::slugFor(""), QString("playlist"));
    QCOMPARE(Playlists::slugFor("..."), QString("playlist"));
    QCOMPARE(Playlists::slugFor("../.."), QString("playlist"));
    QCOMPARE(Playlists::slugFor("../../etc/passwd"), QString("etc-passwd"));
    const QString slug = Playlists::slugFor("../../etc/passwd");
    QVERIFY(!slug.contains('/'));
    QVERIFY(!slug.contains('\\'));
    QVERIFY(!slug.contains(".."));
    QVERIFY(Playlists::slugFor(QString(200, QChar('a'))).size() <= 64);
    QVERIFY(!Playlists::slugFor(QString(80, QChar('a')) + " " + QString(80, QChar('b'))).endsWith('-'));
}

void TestPlaylists::isValidIdRejectsTraversal() {
    QVERIFY(Playlists::isValidId("favorites"));
    QVERIFY(Playlists::isValidId("night-j-pop-2"));
    QVERIFY(Playlists::isValidId("A_b.c"));
    QVERIFY(!Playlists::isValidId(QString()));
    QVERIFY(!Playlists::isValidId("."));
    QVERIFY(!Playlists::isValidId(".."));
    QVERIFY(!Playlists::isValidId("../evil"));
    QVERIFY(!Playlists::isValidId("a/b"));
    QVERIFY(!Playlists::isValidId("a\\b"));
    QVERIFY(!Playlists::isValidId("/etc/passwd"));
    QVERIFY(!Playlists::isValidId("has space"));
    QVERIFY(!Playlists::isValidId("-leading"));
    QVERIFY(!Playlists::isValidId("a..b"));
}

void TestPlaylists::serializeAndParseKeepUnicodeAndContainPaths() {
    QTemporaryDir music;
    QTemporaryDir elsewhere;
    QVERIFY(music.isValid() && elsewhere.isValid());
    const QString inside = trackIn(music.path(), "J-Pop/夜の歌.mp3");
    const QString outside = trackIn(elsewhere.path(), "outside.mp3");
    QVERIFY(!inside.isEmpty() && !outside.isEmpty());

    QList<Playlists::Entry> entries;
    entries.append(Playlists::Entry{inside, "夜の歌 — Night Song", 215});
    entries.append(Playlists::Entry{outside, "Hello, World", 90});
    const QByteArray bytes =
        Playlists::serializeM3u8("夜のプレイリスト", entries, music.path() + "/Playlists", music.path());

    QVERIFY(bytes.startsWith("#EXTM3U\n"));
    QVERIFY(bytes.contains("#PLAYLIST:夜のプレイリスト\n"));
    QVERIFY(bytes.contains("#EXTINF:215,夜の歌 — Night Song\n"));
    QVERIFY(bytes.contains("../J-Pop/夜の歌.mp3\n"));
    QVERIFY(bytes.contains("#EXTINF:90,Hello, World\n"));
    QVERIFY(bytes.contains(outside.toUtf8() + "\n"));
    QVERIFY(!bytes.contains('\r'));

    const Playlists::ParsedM3u8 parsed =
        Playlists::parseM3u8(bytes, "fallback", music.path() + "/Playlists");
    QCOMPARE(parsed.name, QString("夜のプレイリスト"));
    QCOMPARE(static_cast<int>(parsed.entries.size()), 2);
    QCOMPARE(parsed.entries.at(0).path, QDir::cleanPath(inside));
    QCOMPARE(parsed.entries.at(0).title, QString("夜の歌 — Night Song"));
    QCOMPARE(parsed.entries.at(0).duration, 215);
    QCOMPARE(parsed.entries.at(1).path, QDir::cleanPath(outside));
    QCOMPARE(parsed.entries.at(1).title, QString("Hello, World"));
    QCOMPARE(parsed.entries.at(1).duration, 90);
}

void TestPlaylists::parseSkipsMalformedAndBlankLines() {
    const QString base = "/tmp/flowtunes-playlists-parse";
    const QByteArray bytes =
        "\xEF\xBB\xBF#EXTM3U\r\n"
        "\r\n"
        "# a note\r\n"
        "#PLAYLIST:\r\n"
        "#EXTINF:not-a-number,Bad Duration\r\n"
        "first.mp3\r\n"
        "\r\n"
        "#EXTVLCOPT:something\r\n"
        "#EXTINF:201.6,Good, With, Commas\r\n"
        "second.mp3\r\n"
        "#EXTINF:-5,Negative\r\n"
        "third.mp3\r\n"
        "No Extinf Title.mp3\r\n"
        "#EXTINF:99,Unused\r\n"
        "\r\n";

    const Playlists::ParsedM3u8 parsed = Playlists::parseM3u8(bytes, "fallback", base);
    QCOMPARE(parsed.name, QString("fallback"));
    QCOMPARE(static_cast<int>(parsed.entries.size()), 4);

    QCOMPARE(parsed.entries.at(0).path, base + "/first.mp3");
    QCOMPARE(parsed.entries.at(0).title, QString("Bad Duration"));
    QCOMPARE(parsed.entries.at(0).duration, 180);

    // The unknown directive between EXTINF and the path doesn't lose the tag.
    QCOMPARE(parsed.entries.at(1).path, base + "/second.mp3");
    QCOMPARE(parsed.entries.at(1).title, QString("Good, With, Commas"));
    QCOMPARE(parsed.entries.at(1).duration, 202);

    QCOMPARE(parsed.entries.at(2).title, QString("Negative"));
    QCOMPARE(parsed.entries.at(2).duration, 180);

    // No #EXTINF at all: the file's own name stands in.
    QCOMPARE(parsed.entries.at(3).title, QString("No Extinf Title"));
    QCOMPARE(parsed.entries.at(3).duration, 180);
}

void TestPlaylists::parseOfEmptyBytesUsesTheFallbackName() {
    const Playlists::ParsedM3u8 empty = Playlists::parseM3u8({}, "Empty", "/tmp/flowtunes-playlists-parse");
    QCOMPARE(empty.name, QString("Empty"));
    QVERIFY(empty.entries.isEmpty());

    const Playlists::ParsedM3u8 blank =
        Playlists::parseM3u8("\n \r\n\t\n", "Blank", "/tmp/flowtunes-playlists-parse");
    QCOMPARE(blank.name, QString("Blank"));
    QVERIFY(blank.entries.isEmpty());
}

void TestPlaylists::createSlugsNamesAndKeepsIdsUnique() {
    QTemporaryDir folder;
    Playlists lists(folder.path());
    QVERIFY(!QFileInfo::exists(lists.playlistsFolder()));

    const QString first = lists.create("Night J-Pop");
    QCOMPARE(first, QString("night-j-pop"));
    QVERIFY(QFileInfo::exists(lists.playlistsFolder() + "/night-j-pop.m3u8"));
    QCOMPARE(lists.nameOf(first), QString("Night J-Pop"));

    const QString second = lists.create("Night J-Pop");
    QCOMPARE(second, QString("night-j-pop-2"));
    QVERIFY(QFileInfo::exists(lists.playlistsFolder() + "/night-j-pop-2.m3u8"));

    const QString alpha = lists.create("ambient");
    const QString beta = lists.create("Beta");
    QCOMPARE(alpha, QString("ambient"));
    QCOMPARE(beta, QString("beta"));

    const QVariantList items = lists.items();
    QCOMPARE(static_cast<int>(items.size()), 5);
    QCOMPARE(items.at(0).toMap().value("id").toString(), QString("favorites"));
    QCOMPARE(items.at(1).toMap().value("name").toString(), QString("ambient"));
    QCOMPARE(items.at(2).toMap().value("name").toString(), QString("Beta"));
    QCOMPARE(items.at(3).toMap().value("name").toString(), QString("Night J-Pop"));
    QCOMPARE(items.at(4).toMap().value("name").toString(), QString("Night J-Pop"));
    QCOMPARE(items.at(3).toMap().value("count").toInt(), 0);
    QVERIFY(!items.at(3).toMap().value("isFavorites").toBool());

    QVERIFY(lists.create("   ").isEmpty());
    QVERIFY(lists.create("").isEmpty());

    Playlists reloaded(folder.path());
    QCOMPARE(static_cast<int>(reloaded.items().size()), 5);
    QCOMPARE(reloaded.nameOf(second), QString("Night J-Pop"));
}

void TestPlaylists::createWithUnicodeNameKeepsTheDisplayName() {
    QTemporaryDir folder;
    Playlists lists(folder.path());
    const QString id = lists.create("夜のプレイリスト");
    QCOMPARE(id, QString("playlist"));
    QCOMPARE(lists.nameOf(id), QString("夜のプレイリスト"));
    const QByteArray bytes = readFile(lists.playlistsFolder() + "/" + id + ".m3u8");
    QVERIFY(bytes.contains("#PLAYLIST:夜のプレイリスト\n"));

    const QString second = lists.create("朝のプレイリスト");
    QCOMPARE(second, QString("playlist-2"));
    QCOMPARE(lists.nameOf(second), QString("朝のプレイリスト"));

    Playlists reloaded(folder.path());
    QCOMPARE(reloaded.nameOf(id), QString("夜のプレイリスト"));
    QCOMPARE(reloaded.nameOf(second), QString("朝のプレイリスト"));
}

void TestPlaylists::addTrackPreventsDuplicatesAndPersists() {
    QTemporaryDir folder;
    const QString track = trackIn(folder.path(), "J-Pop/夜の歌.mp3");
    QVERIFY(!track.isEmpty());
    Playlists lists(folder.path());
    const QString id = lists.create("Mix");
    QVERIFY(!id.isEmpty());

    QVERIFY(lists.addTrack(id, track, "夜の歌", 210));
    QVERIFY(!lists.addTrack(id, track, "Again", 210));
    // A relative spelling of the same file is the same track.
    QVERIFY(!lists.addTrack(id, "J-Pop/夜の歌.mp3"));
    QCOMPARE(static_cast<int>(lists.trackPaths(id).size()), 1);
    QCOMPARE(lists.trackPaths(id).first(), QDir::cleanPath(track));
    QVERIFY(lists.contains(id, track));

    const QByteArray bytes = readFile(lists.playlistsFolder() + "/" + id + ".m3u8");
    QVERIFY(bytes.startsWith("#EXTM3U\n"));
    QVERIFY(bytes.contains("#PLAYLIST:Mix\n"));
    QVERIFY(bytes.contains("#EXTINF:210,夜の歌\n"));
    QVERIFY(bytes.contains("../J-Pop/夜の歌.mp3\n"));

    Playlists reloaded(folder.path());
    QVERIFY(reloaded.contains(id, track));
    QCOMPARE(static_cast<int>(reloaded.trackPaths(id).size()), 1);
    const QVariantList tracks = reloaded.tracks(id);
    QCOMPARE(static_cast<int>(tracks.size()), 1);
    QCOMPARE(tracks.first().toMap().value("title").toString(), QString("夜の歌"));
    QVERIFY(tracks.first().toMap().value("exists").toBool());
}

void TestPlaylists::addTrackWritesRelativeInsideAndAbsoluteOutside() {
    QTemporaryDir music;
    QTemporaryDir elsewhere;
    const QString inside = trackIn(music.path(), "genre/a.mp3");
    const QString outside = trackIn(elsewhere.path(), "b.mp3");
    QVERIFY(!inside.isEmpty() && !outside.isEmpty());

    Playlists lists(music.path());
    const QString id = lists.create("Mixed");
    QVERIFY(lists.addTrack(id, inside, "Inside", 180));
    QVERIFY(lists.addTrack(id, outside, "Outside", 180));

    const QByteArray bytes = readFile(lists.playlistsFolder() + "/" + id + ".m3u8");
    QVERIFY(bytes.contains("../genre/a.mp3\n"));
    QVERIFY(bytes.contains(outside.toUtf8() + "\n"));

    const QStringList paths = lists.trackPaths(id);
    QCOMPARE(static_cast<int>(paths.size()), 2);
    QCOMPARE(paths.at(0), QDir::cleanPath(inside));
    QCOMPARE(paths.at(1), QDir::cleanPath(outside));

    Playlists reloaded(music.path());
    QCOMPARE(reloaded.trackPaths(id), paths);
}

void TestPlaylists::favoritesToggleAndSurviveReload() {
    QTemporaryDir folder;
    const QString track = trackIn(folder.path(), "J-Pop/favorite.mp3");
    QVERIFY(!track.isEmpty());
    Playlists lists(folder.path());

    QVERIFY(!lists.isFavorite(track));
    QVERIFY(lists.toggleFavorite(track, "Favorite", 180));
    QVERIFY(lists.isFavorite(track));
    QVERIFY(lists.contains("favorites", track));
    QCOMPARE(lists.items().first().toMap().value("count").toInt(), 1);
    QVERIFY(QFileInfo::exists(lists.playlistsFolder() + "/favorites.m3u8"));

    Playlists reloaded(folder.path());
    QVERIFY(reloaded.isFavorite(track));
    QCOMPARE(reloaded.items().first().toMap().value("count").toInt(), 1);
    QVERIFY(reloaded.toggleFavorite(track));
    QVERIFY(!reloaded.isFavorite(track));
    QCOMPARE(reloaded.items().first().toMap().value("count").toInt(), 0);

    Playlists emptyAgain(folder.path());
    QVERIFY(!emptyAgain.isFavorite(track));
}

void TestPlaylists::removeRefusesFavoritesAndNeverDeletesTheMp3() {
    QTemporaryDir folder;
    const QString track = trackIn(folder.path(), "J-Pop/keep.mp3");
    QVERIFY(!track.isEmpty());
    Playlists lists(folder.path());
    QVERIFY(lists.toggleFavorite(track));

    QVERIFY(!lists.remove("favorites"));
    QVERIFY(lists.isFavorite(track));
    QVERIFY(QFileInfo::exists(track));

    const QString id = lists.create("Temp");
    QVERIFY(lists.addTrack(id, track));
    QVERIFY(lists.remove(id));
    QVERIFY(!QFileInfo::exists(lists.playlistsFolder() + "/" + id + ".m3u8"));
    QVERIFY(QFileInfo::exists(track));
    QCOMPARE(lists.nameOf(id), QString());
    QVERIFY(!lists.remove(id));
    QVERIFY(!lists.remove("../x"));
    QVERIFY(!lists.remove(""));
    QCOMPARE(static_cast<int>(lists.items().size()), 1);
}

void TestPlaylists::renameKeepsTheIdAndUpdatesTheDisplayName() {
    QTemporaryDir folder;
    const QString track = trackIn(folder.path(), "J-Pop/renamed.mp3");
    Playlists lists(folder.path());
    const QString id = lists.create("Old Name");
    QVERIFY(lists.addTrack(id, track));

    QVERIFY(lists.rename(id, "New Name"));
    QCOMPARE(lists.nameOf(id), QString("New Name"));
    QVERIFY(QFileInfo::exists(lists.playlistsFolder() + "/old-name.m3u8"));
    QVERIFY(!QFileInfo::exists(lists.playlistsFolder() + "/new-name.m3u8"));
    QVERIFY(readFile(lists.playlistsFolder() + "/old-name.m3u8").contains("#PLAYLIST:New Name\n"));
    QCOMPARE(static_cast<int>(lists.trackPaths(id).size()), 1);

    QVERIFY(!lists.rename("favorites", "Favs"));
    QVERIFY(!lists.rename(id, "   "));
    QVERIFY(!lists.rename("missing", "Whatever"));
    QVERIFY(!lists.rename("../x", "Whatever"));

    Playlists reloaded(folder.path());
    QCOMPARE(reloaded.nameOf(id), QString("New Name"));
    QCOMPARE(static_cast<int>(reloaded.trackPaths(id).size()), 1);
}

void TestPlaylists::tracksEnrichFromSidecarAndFileName() {
    QTemporaryDir folder;
    const QString rooted = trackIn(folder.path(), "J-Pop/20260101-110000-100bpm-C-major.mp3");
    const QString named = trackIn(folder.path(), "J-Pop/20260101-120000-128bpm-C#-minor.mp3");
    const QString missing = folder.path() + "/J-Pop/20260101-130000-90bpm-A-minor.mp3";
    const QString broken = trackIn(folder.path(), "J-Pop/broken.mp3");
    QVERIFY(!rooted.isEmpty() && !named.isEmpty() && !broken.isEmpty());

    const QString stem = folder.path() + "/J-Pop/20260101-110000-100bpm-C-major";
    QJsonObject recipe{{"audio_codes", "[[1,2]]"}, {"caption", "a song"}};
    QJsonObject sidecar{{"title", "夜の歌 (Remastered)"},
                        {"title_en", "Night Song"},
                        {"title_ja", "夜の歌"},
                        {"genre", "J-Pop"},
                        {"bpm", 132},
                        {"key", "F# minor"},
                        {"recipe", recipe}};
    QVERIFY(!writeFile(stem + ".json", QJsonDocument(sidecar).toJson()).isEmpty());
    QVERIFY(!writeFile(folder.path() + "/J-Pop/broken.json", "not json").isEmpty());

    Playlists lists(folder.path());
    const QString id = lists.create("Metadata");
    QVERIFY(lists.addTrack(id, rooted, "Fallback Title", 180));
    QVERIFY(lists.addTrack(id, named, "From EXTINF", 180));
    QVERIFY(lists.addTrack(id, missing, QString(), 180));
    QVERIFY(lists.addTrack(id, broken, "Broken Sidecar", 180));

    const QVariantList tracks = lists.tracks(id);
    QCOMPARE(static_cast<int>(tracks.size()), 4);

    const QVariantMap enriched = tracks.at(0).toMap();
    QCOMPARE(enriched.value("path").toString(), QDir::cleanPath(rooted));
    QCOMPARE(enriched.value("title").toString(), QString("夜の歌 (Remastered)"));
    QCOMPARE(enriched.value("titleEn").toString(), QString("Night Song"));
    QCOMPARE(enriched.value("titleJa").toString(), QString("夜の歌"));
    QCOMPARE(enriched.value("genre").toString(), QString("J-Pop"));
    // The sidecar wins over the 100bpm in the file's name.
    QCOMPARE(enriched.value("bpm").toInt(), 132);
    QCOMPARE(enriched.value("key").toString(), QString("F# minor"));
    QVERIFY(enriched.value("hasRecipe").toBool());
    QVERIFY(enriched.value("exists").toBool());

    const QVariantMap fromName = tracks.at(1).toMap();
    QCOMPARE(fromName.value("title").toString(), QString("From EXTINF"));
    QCOMPARE(fromName.value("bpm").toInt(), 128);
    QCOMPARE(fromName.value("key").toString(), QString("C# minor"));
    QVERIFY(!fromName.value("hasRecipe").toBool());
    QVERIFY(fromName.value("exists").toBool());

    const QVariantMap gone = tracks.at(2).toMap();
    QCOMPARE(gone.value("title").toString(), QString("20260101-130000-90bpm-A-minor"));
    QCOMPARE(gone.value("bpm").toInt(), 90);
    QCOMPARE(gone.value("key").toString(), QString("A minor"));
    QVERIFY(!gone.value("hasRecipe").toBool());
    QVERIFY(!gone.value("exists").toBool());

    const QVariantMap unreadable = tracks.at(3).toMap();
    QCOMPARE(unreadable.value("title").toString(), QString("Broken Sidecar"));
    QCOMPARE(unreadable.value("bpm").toInt(), 0);
    QCOMPARE(unreadable.value("key").toString(), QString());
    QVERIFY(!unreadable.value("hasRecipe").toBool());
    QVERIFY(unreadable.value("exists").toBool());
}

void TestPlaylists::containsAndPlaylistsForTrackFollowItemsOrder() {
    QTemporaryDir folder;
    const QString first = trackIn(folder.path(), "J-Pop/first.mp3");
    const QString second = trackIn(folder.path(), "J-Pop/second.mp3");
    QVERIFY(!first.isEmpty() && !second.isEmpty());
    Playlists lists(folder.path());

    QVERIFY(lists.toggleFavorite(first, "First"));
    const QString alpha = lists.create("Alpha");
    const QString beta = lists.create("Beta");
    QVERIFY(lists.addTrack(alpha, first, "First"));
    QVERIFY(lists.addTrack(alpha, second, "Second"));
    QVERIFY(lists.addTrack(beta, second, "Second"));

    QVERIFY(lists.contains("favorites", first));
    QVERIFY(lists.contains(alpha, "J-Pop/first.mp3"));
    QVERIFY(!lists.contains(beta, first));
    QVERIFY(!lists.contains("missing", first));

    QCOMPARE(lists.playlistsForTrack(first), QStringList({"favorites", alpha}));
    QCOMPARE(lists.playlistsForTrack(second), QStringList({alpha, beta}));
    QVERIFY(lists.playlistsForTrack(folder.path() + "/absent.mp3").isEmpty());

    QCOMPARE(lists.nameOf(alpha), QString("Alpha"));
    QCOMPARE(lists.nameOf("nope"), QString());
    QCOMPARE(lists.trackPaths(alpha), QStringList({QDir::cleanPath(first), QDir::cleanPath(second)}));
    QVERIFY(lists.trackPaths("nope").isEmpty());
    QVERIFY(lists.tracks("nope").isEmpty());
}

void TestPlaylists::removeTrackAndToggleTrack() {
    QTemporaryDir folder;
    const QString first = trackIn(folder.path(), "J-Pop/first.mp3");
    const QString second = trackIn(folder.path(), "J-Pop/second.mp3");
    Playlists lists(folder.path());
    const QString id = lists.create("Mix");

    QVERIFY(lists.addTrack(id, first));
    QVERIFY(lists.addTrack(id, second));
    QVERIFY(lists.removeTrack(id, first));
    QVERIFY(!lists.removeTrack(id, first));
    QVERIFY(!lists.contains(id, first));
    QCOMPARE(static_cast<int>(lists.trackPaths(id).size()), 1);

    QVERIFY(lists.toggleTrack(id, first));
    QVERIFY(lists.contains(id, first));
    QCOMPARE(static_cast<int>(lists.trackPaths(id).size()), 2);
    QVERIFY(lists.toggleTrack(id, first));
    QVERIFY(!lists.contains(id, first));
    QCOMPARE(static_cast<int>(lists.trackPaths(id).size()), 1);

    QVERIFY(!lists.toggleTrack("missing", second));
    QVERIFY(!lists.toggleTrack(id, ""));
    QVERIFY(!lists.removeTrack("missing", second));
    QVERIFY(!lists.addTrack("missing", second));
}

void TestPlaylists::reloadPicksUpFilesWrittenElsewhere() {
    QTemporaryDir folder;
    const QString track = trackIn(folder.path(), "J-Pop/ext.mp3");
    Playlists lists(folder.path());
    QVERIFY(QDir().mkpath(lists.playlistsFolder()));

    const QString trip = lists.playlistsFolder() + "/road-trip.m3u8";
    QVERIFY(!writeFile(trip,
                       "#EXTM3U\n"
                       "#PLAYLIST:Road Trip\n"
                       "#EXTINF:180,Road Song\n"
                       "../J-Pop/ext.mp3\n")
                 .isEmpty());
    lists.reload();

    QVariantList items = lists.items();
    QCOMPARE(static_cast<int>(items.size()), 2);
    const QVariantMap tripItem = itemFor(items, "road-trip");
    QCOMPARE(tripItem.value("name").toString(), QString("Road Trip"));
    QCOMPARE(tripItem.value("count").toInt(), 1);
    QCOMPARE(tripItem.value("path").toString(), trip);
    QCOMPARE(lists.trackPaths("road-trip"), QStringList({QDir::cleanPath(track)}));
    QCOMPARE(lists.tracks("road-trip").first().toMap().value("title").toString(), QString("Road Song"));

    // A file whose name couldn't be a safe id is not a playlist.
    QVERIFY(!writeFile(lists.playlistsFolder() + "/bad name.m3u8", "#EXTM3U\n").isEmpty());
    lists.reload();
    QCOMPARE(static_cast<int>(lists.items().size()), 2);

    // The favorites file can be changed outside the app too.
    QVERIFY(!writeFile(lists.playlistsFolder() + "/favorites.m3u8",
                       "#EXTM3U\n"
                       "#PLAYLIST:Favorites\n"
                       "#EXTINF:120,Favorite\n"
                       "../J-Pop/ext.mp3\n")
                 .isEmpty());
    lists.reload();
    QVERIFY(lists.isFavorite(track));
    QCOMPARE(lists.items().first().toMap().value("count").toInt(), 1);

    // An empty custom file is still a playlist, named after its file.
    QVERIFY(!writeFile(lists.playlistsFolder() + "/empty.m3u8", "").isEmpty());
    lists.reload();
    items = lists.items();
    QCOMPARE(static_cast<int>(items.size()), 3);
    QCOMPARE(itemFor(items, "empty").value("name").toString(), QString("empty"));
    QCOMPARE(itemFor(items, "empty").value("count").toInt(), 0);
}

void TestPlaylists::saveLeavesNoTemporaryFiles() {
    QTemporaryDir folder;
    Playlists lists(folder.path());
    const QString id = lists.create("Atomic");
    QVERIFY(!id.isEmpty());

    const QDir playlists(lists.playlistsFolder());
    const QStringList names = playlists.entryList(QDir::Files | QDir::Hidden | QDir::System);
    QCOMPARE(names, QStringList({id + ".m3u8"}));
}

void TestPlaylists::removingAPlaylistWhoseFileVanishedStillWorks() {
    QTemporaryDir folder;
    Playlists lists(folder.path());
    const QString id = lists.create("Gone");
    QVERIFY(QFile::remove(lists.playlistsFolder() + "/" + id + ".m3u8"));
    QVERIFY(lists.remove(id));
    QCOMPARE(lists.nameOf(id), QString());
}

QTEST_GUILESS_MAIN(TestPlaylists)

#include "unit_playlists.moc"
