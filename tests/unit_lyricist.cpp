// The Lyricist on its own: what it makes of an OpenAI-compatible server's
// answers, and what it does when there is no server, no answer, or no time.
// A fake model stands in for the real one on a local socket, so nothing here
// ever reaches the network the desktop is on.

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

#include "lyricist.h"

namespace {

const QString defaultModel = QStringLiteral("local");
const QString defaultEndpoint = QStringLiteral("http://127.0.0.1:11436/v1");

// A song the model might write: enough sung lines, tags that aren't sung.
QString songJson() {
    return QStringLiteral(R"({
        "title_romaji": "Yoru ni Kakeru",
        "title_ja": "夜に駆ける",
        "title_en": "Racing into the Night",
        "lyrics_romaji": "[Verse 1]\nKimi no koe ga kikoeru\nYoru no sora ni\nHoshi ga furisosogu\n[Chorus]\nHashiridasu yo\nMou tomaranai\nAsa ga kuru made\nKoko ni iru yo",
        "lyrics_ja": "[Verse 1]\n君の声が聞こえる\n夜の空に\n星が降り注ぐ\n[Chorus]\n走り出すよ\nもう止まらない\n朝が来るまで\nここにいるよ"
    })");
}

QString translationJson() {
    return QStringLiteral(R"({
        "title_romaji": "Yoru ni Kakeru",
        "title_ja": "夜に駆ける",
        "title_en": "Racing into the Night"
    })");
}

// What an OpenAI-compatible chat endpoint answers: the model's text inside
// the envelope, as it would be in `choices[0].message.content`.
QByteArray chatBody(const QString &content) {
    QJsonObject message;
    message["role"] = QStringLiteral("assistant");
    message["content"] = content;
    QJsonObject choice;
    choice["index"] = 0;
    choice["message"] = message;
    choice["finish_reason"] = QStringLiteral("stop");
    QJsonObject root;
    root["id"] = QStringLiteral("chatcmpl-test");
    root["object"] = QStringLiteral("chat.completion");
    root["model"] = QStringLiteral("test-model");
    root["choices"] = QJsonArray{choice};
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QByteArray httpResponse(int status, const QByteArray &body) {
    const QByteArray reason = status == 200 ? "OK" : status == 500 ? "Internal Server Error" : "Error";
    return "HTTP/1.1 " + QByteArray::number(status) + " " + reason
           + "\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size())
           + "\r\nConnection: close\r\n\r\n" + body;
}

// A language model on a local socket: it reads each request, remembers it, and
// answers as told. A silent one takes the request and never answers, which is
// how a server that hangs looks to the client.
class FakeModel : public QObject {
public:
    enum Answer { Song, Failure, Silent };

    Answer answer = Song;
    QString content = songJson();
    int delayMs = 0;
    int requests = 0;
    QStringList requestLines;
    QList<QByteArray> bodies;
    QByteArray lastRequest;
    QTcpServer server;

    FakeModel() {
        if (!server.listen(QHostAddress::LocalHost, 0))
            qFatal("the fake language model could not listen");
        connect(&server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = server.nextPendingConnection()) {
                auto buffer = std::make_shared<QByteArray>();
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket, buffer] {
                    *buffer += socket->readAll();
                    const qsizetype headEnd = buffer->indexOf("\r\n\r\n");
                    if (headEnd < 0)
                        return;
                    qsizetype length = 0;
                    for (const QByteArray &line : buffer->left(headEnd).split('\n'))
                        if (line.toLower().startsWith("content-length:"))
                            length = line.mid(15).trimmed().toLongLong();
                    if (buffer->size() < headEnd + 4 + length)
                        return;
                    lastRequest = *buffer;
                    requestLines << QString::fromLatin1(buffer->left(buffer->indexOf("\r\n")));
                    bodies << buffer->mid(headEnd + 4, length);
                    buffer->clear();
                    ++requests;
                    if (answer == Silent)
                        return;
                    const Answer reply = answer;
                    const QString text = content;
                    QTimer::singleShot(delayMs, socket, [socket, reply, text] {
                        if (socket->state() != QAbstractSocket::ConnectedState)
                            return;
                        const QByteArray body = reply == Failure
                            ? QByteArray("{\"error\":{\"message\":\"the model is down\"}}")
                            : chatBody(text);
                        socket->write(httpResponse(reply == Failure ? 500 : 200, body));
                        socket->disconnectFromHost();
                    });
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    QString url() const { return QStringLiteral("http://127.0.0.1:%1/v1").arg(server.serverPort()); }
    QJsonObject lastBody() const { return QJsonDocument::fromJson(bodies.last()).object(); }
};

// A port with nobody behind it, for the connection that is refused.
quint16 unusedPort() {
    QTcpServer probe;
    probe.listen(QHostAddress::LocalHost, 0);
    const quint16 port = probe.serverPort();
    probe.close();
    return port;
}

struct WrittenAnswer {
    bool called = false;
    Lyricist::Written written;
};

struct TranslatedAnswer {
    bool called = false;
    Lyricist::Translation translation;
};

// The folder QSettings puts its organization's file in, one level above the
// organization's own: the path QSettings::setPath wants.
QString settingsRootOf(const QSettings &settings)
{
    return QDir::cleanPath(QFileInfo(settings.fileName()).dir().path() + QStringLiteral("/.."));
}

// Keeps a test's settings in an empty folder, with the paths it found put
// back afterwards even when a check fails.
class SettingsSandbox {
public:
    SettingsSandbox()
        : m_userPath(settingsRootOf(QSettings())),
          m_systemPath(settingsRootOf(QSettings(QSettings::IniFormat, QSettings::SystemScope,
                                                 QStringLiteral("flowtunes"), QStringLiteral("flowtunes"))))
    {
        if (!folder.isValid())
            return;
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, folder.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, folder.path());
        QSettings::setPath(QSettings::NativeFormat, QSettings::SystemScope, folder.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, folder.path());
        QStandardPaths::setTestModeEnabled(false);
    }
    ~SettingsSandbox() {
        // An empty path is not "the default" to QSettings: it is the root.
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_userPath);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_userPath);
        QSettings::setPath(QSettings::NativeFormat, QSettings::SystemScope, m_systemPath);
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, m_systemPath);
    }

    QTemporaryDir folder;

private:
    QString m_userPath;
    QString m_systemPath;
};

} // namespace

class LyricistTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        // The app's own settings, in the test folder: never the user's.
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("flowtunes"));
        QCoreApplication::setApplicationName(QStringLiteral("flowtunes"));
    }

    void init() {
        QSettings().clear();
        qunsetenv("FLOWTUNES_LLM_URL");
        qunsetenv("FLOWTUNES_LLM_KEY");
        qunsetenv("FLOWTUNES_LLM_MODEL");
    }

    void testModeLeavesTheEndpointEmpty() {
        // The rule the whole unit suite rests on: in test mode, with no
        // endpoint handed in, there is nowhere to call even when the
        // environment names one.
        FakeModel model;
        qputenv("FLOWTUNES_LLM_URL", model.url().toUtf8());
        Lyricist unconfigured;
        QVERIFY(unconfigured.endpoint().isEmpty());
        QVERIFY(!unconfigured.configured());
        QCOMPARE(unconfigured.model(), defaultModel);

        WrittenAnswer answer;
        unconfigured.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        });
        QVERIFY(answer.called);
        QVERIFY(!answer.written.ok);
        QVERIFY(!unconfigured.lastError().isEmpty());
        QTest::qWait(150);
        QCOMPARE(model.requests, 0);

        // An injected endpoint is the way through the wall.
        Lyricist::Config injected;
        injected.url = model.url();
        Lyricist configured(injected);
        QCOMPARE(configured.endpoint(), model.url());
        QVERIFY(configured.configured());
    }

    void explicitConfigIsUsedAsGiven() {
        Lyricist::Config config;
        config.url = QStringLiteral("http://127.0.0.1:9/v1");
        config.key = QStringLiteral("a-key");
        config.model = QStringLiteral("a-model");
        Lyricist lyricist(config);
        QCOMPARE(lyricist.endpoint(), QStringLiteral("http://127.0.0.1:9/v1"));
        QCOMPARE(lyricist.model(), QStringLiteral("a-model"));
        QVERIFY(lyricist.configured());
        QVERIFY(lyricist.reachable());
        QVERIFY(lyricist.enabled());
        QVERIFY(!lyricist.allGenres());
        QVERIFY(lyricist.lastError().isEmpty());
    }

    void settingsPersistEnabledAndAllGenres() {
        Lyricist defaults;
        QVERIFY(defaults.enabled());
        QVERIFY(!defaults.allGenres());
        QSignalSpy changed(&defaults, &Lyricist::changed);
        defaults.setEnabled(false);
        defaults.setAllGenres(true);
        QCOMPARE(changed.count(), 2);
        QCOMPARE(QSettings().value(QStringLiteral("llm/enabled")).toBool(), false);
        QCOMPARE(QSettings().value(QStringLiteral("llm/allGenres")).toBool(), true);

        Lyricist loaded;
        QVERIFY(!loaded.enabled());
        QVERIFY(loaded.allGenres());
        // Setting what is already set changes nothing and tells no one.
        loaded.setEnabled(false);
        loaded.setAllGenres(true);
        QCOMPARE(changed.count(), 2);
    }

    void modelComesFromConfigThenEnvironmentThenSettings() {
        FakeModel model;
        Lyricist::Config config;
        config.url = model.url();

        qputenv("FLOWTUNES_LLM_MODEL", "env-model");
        QSettings().setValue(QStringLiteral("llm/model"), QStringLiteral("settings-model"));
        config.model = QStringLiteral("config-model");
        Lyricist fromConfig(config);
        QCOMPARE(fromConfig.model(), QStringLiteral("config-model"));

        config.model.clear();
        Lyricist fromEnvironment(config);
        QCOMPARE(fromEnvironment.model(), QStringLiteral("env-model"));

        qunsetenv("FLOWTUNES_LLM_MODEL");
        Lyricist fromSettings(config);
        QCOMPARE(fromSettings.model(), QStringLiteral("settings-model"));

        QSettings().remove(QStringLiteral("llm/model"));
        Lyricist fromDefault(config);
        QCOMPARE(fromDefault.model(), defaultModel);
    }

    void keyComesFromConfigThenEnvironmentThenSettings() {
        FakeModel model;
        Lyricist::Config config;
        config.url = model.url();

        const auto bearerOf = [](const QByteArray &request) {
            for (const QByteArray &line : request.split('\n'))
                if (line.toLower().startsWith("authorization:"))
                    return QString::fromLatin1(line.mid(14).trimmed());
            return QString();
        };

        config.key = QStringLiteral("config-key");
        Lyricist fromConfig(config);
        WrittenAnswer first;
        fromConfig.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            first.called = true;
            first.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(first.called, 5000);
        QCOMPARE(bearerOf(model.lastRequest), QStringLiteral("Bearer config-key"));

        config.key.clear();
        qputenv("FLOWTUNES_LLM_KEY", "env-key");
        QSettings().setValue(QStringLiteral("llm/key"), QStringLiteral("settings-key"));
        Lyricist fromEnvironment(config);
        WrittenAnswer second;
        fromEnvironment.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            second.called = true;
            second.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(second.called, 5000);
        QCOMPARE(bearerOf(model.lastRequest), QStringLiteral("Bearer env-key"));

        qunsetenv("FLOWTUNES_LLM_KEY");
        Lyricist fromSettings(config);
        WrittenAnswer third;
        fromSettings.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            third.called = true;
            third.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(third.called, 5000);
        QCOMPARE(bearerOf(model.lastRequest), QStringLiteral("Bearer settings-key"));
    }

    void aRequestWithoutAKeyCarriesNoAuthorization() {
        // The model on this machine needs no key, and a local server should
        // not be handed a made-up one.
        FakeModel model;
        Lyricist::Config config;
        config.url = model.url();
        Lyricist lyricist(config);
        WrittenAnswer answer;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);
        QVERIFY(answer.written.ok);
        QVERIFY(!model.lastRequest.toLower().contains("authorization:"));
    }

    void aTrailingSlashOnTheEndpointIsNotDoubled() {
        FakeModel model;
        Lyricist::Config config;
        config.url = model.url() + "/";
        Lyricist lyricist(config);
        QCOMPARE(lyricist.endpoint(), model.url());

        WrittenAnswer answer;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);
        QVERIFY(answer.written.ok);
        QCOMPARE(model.requestLines.size(), 1);
        QVERIFY(model.requestLines.first().startsWith(QStringLiteral("POST /v1/chat/completions ")));
    }

    void containsJapaneseFindsEveryScript() {
        QVERIFY(Lyricist::containsJapanese(QString::fromUtf8("夜に駆ける")));
        QVERIFY(Lyricist::containsJapanese(QString::fromUtf8("さくら")));
        QVERIFY(Lyricist::containsJapanese(QString::fromUtf8("サクラ")));
        QVERIFY(Lyricist::containsJapanese(QString::fromUtf8("ﾃｽﾄ")));
        QVERIFY(Lyricist::containsJapanese(QString::fromUtf8("忘れてしまおう")));
        QVERIFY(Lyricist::containsJapanese(QString::fromUtf8("東京")));
        QVERIFY(!Lyricist::containsJapanese(QStringLiteral("Sakura")));
        QVERIFY(!Lyricist::containsJapanese(QStringLiteral("J-Pop 2026")));
        QVERIFY(!Lyricist::containsJapanese(QString::fromUtf8("café")));
        QVERIFY(!Lyricist::containsJapanese(QString()));
    }

    void looksLikeVocalizingSkipsOnlyFiller() {
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("Mmm mmm mmm")));
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("Whoa-oh-oh")));
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("La la la")));
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("Ooh, ooh!")));
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("Na na na na")));
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("Yeah yeah")));
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("Hmm...")));
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("Mmm-hmm")));
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("La-la-la")));
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("Ahh ahh")));
        QVERIFY(Lyricist::looksLikeVocalizing(QStringLiteral("Woo-woo")));
        QVERIFY(!Lyricist::looksLikeVocalizing(QStringLiteral("Sakura")));
        QVERIFY(!Lyricist::looksLikeVocalizing(QStringLiteral("La La Land")));
        QVERIFY(!Lyricist::looksLikeVocalizing(QString::fromUtf8("夜に駆ける")));
        QVERIFY(!Lyricist::looksLikeVocalizing(QStringLiteral("Night J-Pop")));
        QVERIFY(!Lyricist::looksLikeVocalizing(QString()));
    }

    void extractJsonReadsPlainJson() {
        const QJsonObject plain = Lyricist::extractJson(QStringLiteral("{\"title_romaji\":\"Sakura\"}"));
        QCOMPARE(plain.value(QStringLiteral("title_romaji")).toString(), QStringLiteral("Sakura"));
        const QJsonObject nested = Lyricist::extractJson(
            QStringLiteral("{\"song\":{\"title\":\"x\"},\"ok\":true}"));
        QCOMPARE(nested.value(QStringLiteral("song")).toObject().value(QStringLiteral("title")).toString(),
                 QStringLiteral("x"));
        QVERIFY(Lyricist::extractJson(QStringLiteral("I can't write that.")).isEmpty());
        QVERIFY(Lyricist::extractJson(QStringLiteral("{\"a\": }")).isEmpty());
        QVERIFY(Lyricist::extractJson(QString()).isEmpty());
    }

    void extractJsonReadsMarkdownFences() {
        const QJsonObject fenced = Lyricist::extractJson(
            QStringLiteral("```json\n{\"title_romaji\":\"Yoru ni Kakeru\"}\n```"));
        QCOMPARE(fenced.value(QStringLiteral("title_romaji")).toString(), QStringLiteral("Yoru ni Kakeru"));
        const QJsonObject unlabelled = Lyricist::extractJson(
            QStringLiteral("```\n{\"title_romaji\":\"Sakura\"}\n```"));
        QCOMPARE(unlabelled.value(QStringLiteral("title_romaji")).toString(), QStringLiteral("Sakura"));
    }

    void extractJsonReadsJsonAmongProse() {
        const QJsonObject found = Lyricist::extractJson(
            QStringLiteral("Here are the lyrics you asked for:\n{\"title_romaji\":\"Haru\"}\nI hope they sing well."));
        QCOMPARE(found.value(QStringLiteral("title_romaji")).toString(), QStringLiteral("Haru"));
        const QJsonObject braced = Lyricist::extractJson(
            QStringLiteral("Use {curly} braces like this: {\"title_romaji\":\"Natsu\"} — enjoy."));
        QCOMPARE(braced.value(QStringLiteral("title_romaji")).toString(), QStringLiteral("Natsu"));
    }

    void extractJsonKeepsBracesInsideStrings() {
        const QJsonObject found = Lyricist::extractJson(
            QStringLiteral("{\"lyrics\":\"{la la} [Chorus] {x}\",\"title_romaji\":\"Fuyu\"}"));
        QCOMPARE(found.value(QStringLiteral("title_romaji")).toString(), QStringLiteral("Fuyu"));
        QCOMPARE(found.value(QStringLiteral("lyrics")).toString(), QStringLiteral("{la la} [Chorus] {x}"));
    }

    void parseWrittenReadsAnEnvelope() {
        const Lyricist::Written written = Lyricist::parseWritten(chatBody(songJson()));
        QVERIFY2(written.ok, qPrintable(written.error));
        QCOMPARE(written.titleRomaji, QStringLiteral("Yoru ni Kakeru"));
        QCOMPARE(written.titleJa, QString::fromUtf8("夜に駆ける"));
        QCOMPARE(written.titleEn, QStringLiteral("Racing into the Night"));
        QVERIFY(written.lyricsRomaji.contains(QStringLiteral("[Chorus]")));
        QVERIFY(written.lyricsJa.contains(QString::fromUtf8("走り出すよ")));
        QVERIFY(written.error.isEmpty());
    }

    void parseWrittenReadsAFencedAnswer() {
        const Lyricist::Written written = Lyricist::parseWritten(
            chatBody(QStringLiteral("```json\n") + songJson() + QStringLiteral("\n```")));
        QVERIFY2(written.ok, qPrintable(written.error));
        QCOMPARE(written.titleEn, QStringLiteral("Racing into the Night"));
    }

    void parseWrittenReadsTheSongJsonItself() {
        // Some servers hand back the object without the chat envelope around it.
        const Lyricist::Written written = Lyricist::parseWritten(songJson().toUtf8());
        QVERIFY2(written.ok, qPrintable(written.error));
        QCOMPARE(written.titleRomaji, QStringLiteral("Yoru ni Kakeru"));
    }

    void parseWrittenNeedsFourSungLines() {
        const auto writtenWith = [](const QString &lyrics) {
            QJsonObject song;
            song["title_romaji"] = QStringLiteral("A Song");
            song["lyrics_romaji"] = lyrics;
            QJsonObject root;
            root["choices"] = QJsonArray{QJsonObject{{QStringLiteral("message"),
                                                       QJsonObject{{QStringLiteral("content"),
                                                                    QString::fromUtf8(
                                                                        QJsonDocument(song).toJson(QJsonDocument::Compact))}}}}};
            return Lyricist::parseWritten(QJsonDocument(root).toJson(QJsonDocument::Compact));
        };

        const Lyricist::Written three = writtenWith(QStringLiteral("[Verse 1]\nichi\nni\n[Chorus]\nsan"));
        QVERIFY(!three.ok);
        QVERIFY(!three.error.isEmpty());

        // Tags are not sung, however many of them there are.
        const Lyricist::Written tagged = writtenWith(
            QStringLiteral("[Verse 1]\n[Chorus]\n[Bridge]\n[Outro]\nichi\nni\nsan"));
        QVERIFY(!tagged.ok);

        const Lyricist::Written four = writtenWith(
            QStringLiteral("[Verse 1]\nichi\nni\nsan\n[Chorus]\nyon"));
        QVERIFY2(four.ok, qPrintable(four.error));
    }

    void parseWrittenNeedsATitle() {
        QJsonObject song;
        song["title_romaji"] = QString();
        song["lyrics_romaji"] = QStringLiteral("ichi\nni\nsan\nyon");
        const QByteArray body = QJsonDocument(song).toJson(QJsonDocument::Compact);
        const Lyricist::Written written = Lyricist::parseWritten(body);
        QVERIFY(!written.ok);
        QVERIFY(written.error.contains(QStringLiteral("title")));
    }

    void parseWrittenTakesAJapaneseTitleAndIgnoresEchoes() {
        // Only one title field is needed; the player can show the original.
        QJsonObject japanese;
        japanese["title_ja"] = QString::fromUtf8("夜に駆ける");
        japanese["lyrics_romaji"] = QStringLiteral("ichi\nni\nsan\nyon");
        const Lyricist::Written titled = Lyricist::parseWritten(
            QJsonDocument(japanese).toJson(QJsonDocument::Compact));
        QVERIFY2(titled.ok, qPrintable(titled.error));
        QCOMPARE(titled.titleRomaji, QString::fromUtf8("夜に駆ける"));
        QVERIFY(titled.titleJa.isEmpty());

        // An "English translation" that is the name itself is no subtitle.
        QJsonObject english;
        english["title_romaji"] = QStringLiteral("Night Dancer");
        english["title_ja"] = QStringLiteral("Night Dancer");
        english["title_en"] = QStringLiteral("Night Dancer");
        english["lyrics_romaji"] = QStringLiteral("ichi\nni\nsan\nyon");
        const Lyricist::Written echoed = Lyricist::parseWritten(
            QJsonDocument(english).toJson(QJsonDocument::Compact));
        QVERIFY2(echoed.ok, qPrintable(echoed.error));
        QVERIFY(echoed.titleEn.isEmpty());
        QVERIFY(echoed.titleJa.isEmpty());
    }

    void parseWrittenRejectsGarbage() {
        const Lyricist::Written written = Lyricist::parseWritten(chatBody(QStringLiteral("I only write haiku.")));
        QVERIFY(!written.ok);
        QVERIFY(!written.error.isEmpty());

        const Lyricist::Written emptyEnvelope = Lyricist::parseWritten(QByteArray("not even json"));
        QVERIFY(!emptyEnvelope.ok);
        QVERIFY(!emptyEnvelope.error.isEmpty());
    }

    void parseTranslationReadsGlosses() {
        const Lyricist::Translation translation = Lyricist::parseTranslation(chatBody(translationJson()));
        QVERIFY2(translation.ok, qPrintable(translation.error));
        QCOMPARE(translation.titleRomaji, QStringLiteral("Yoru ni Kakeru"));
        QCOMPARE(translation.titleJa, QString::fromUtf8("夜に駆ける"));
        QCOMPARE(translation.titleEn, QStringLiteral("Racing into the Night"));
    }

    void parseTranslationAllowsAnEmptyEnglishTitle() {
        // A vocalizing title has nothing to translate, and the model says so
        // with an empty title_en rather than an echo.
        QJsonObject vocalizing;
        vocalizing["title_romaji"] = QStringLiteral("Mmm mmm mmm");
        vocalizing["title_ja"] = QStringLiteral("Mmm mmm mmm");
        vocalizing["title_en"] = QString();
        const Lyricist::Translation quiet = Lyricist::parseTranslation(
            QJsonDocument(vocalizing).toJson(QJsonDocument::Compact));
        QVERIFY(quiet.ok);
        QVERIFY(quiet.titleEn.isEmpty());
        QVERIFY(quiet.titleJa.isEmpty());

        // An English title that comes back as its own translation is no
        // translation; anything else would put the same line under itself.
        QJsonObject english;
        english["title_romaji"] = QStringLiteral("Night Dancer");
        english["title_ja"] = QStringLiteral("Night Dancer");
        english["title_en"] = QStringLiteral("Night Dancer");
        const Lyricist::Translation echoed = Lyricist::parseTranslation(
            QJsonDocument(english).toJson(QJsonDocument::Compact));
        QVERIFY(echoed.ok);
        QVERIFY(echoed.titleEn.isEmpty());
        QVERIFY(echoed.titleJa.isEmpty());
    }

    void parseTranslationRejectsGarbage() {
        const Lyricist::Translation translation = Lyricist::parseTranslation(
            chatBody(QStringLiteral("That title is already English.")));
        QVERIFY(!translation.ok);
        QVERIFY(!translation.error.isEmpty());
    }

    void composePostsToChatCompletions() {
        FakeModel model;
        Lyricist::Config config;
        config.url = model.url();
        config.key = QStringLiteral("test-key");
        config.model = QStringLiteral("test-model");
        Lyricist lyricist(config);
        QSignalSpy changed(&lyricist, &Lyricist::changed);

        WrittenAnswer answer;
        lyricist.compose(QStringLiteral("J-Pop"), QStringLiteral("vocal j-pop song, bright"), QStringLiteral("ja"),
                         [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);

        QVERIFY2(answer.written.ok, qPrintable(answer.written.error));
        QCOMPARE(answer.written.titleRomaji, QStringLiteral("Yoru ni Kakeru"));
        QCOMPARE(answer.written.titleJa, QString::fromUtf8("夜に駆ける"));
        QCOMPARE(answer.written.titleEn, QStringLiteral("Racing into the Night"));
        QVERIFY(!answer.written.lyricsRomaji.isEmpty());
        QCOMPARE(model.requests, 1);
        QVERIFY(model.requestLines.first().startsWith(QStringLiteral("POST /v1/chat/completions ")));
        QVERIFY(model.lastRequest.contains("Authorization: Bearer test-key"));

        const QJsonObject body = model.lastBody();
        QCOMPARE(body.value(QStringLiteral("model")).toString(), QStringLiteral("test-model"));
        const QJsonArray messages = body.value(QStringLiteral("messages")).toArray();
        QCOMPARE(messages.size(), 2);
        QCOMPARE(messages.at(0).toObject().value(QStringLiteral("role")).toString(), QStringLiteral("system"));
        const QString prompt = messages.at(1).toObject().value(QStringLiteral("content")).toString();
        QVERIFY(prompt.contains(QStringLiteral("J-Pop")));
        QVERIFY(prompt.contains(QStringLiteral("vocal j-pop song, bright")));
        QVERIFY(prompt.contains(QStringLiteral("Japanese")));
        QVERIFY(lyricist.lastError().isEmpty());
        QVERIFY(lyricist.reachable());
        QCOMPARE(changed.count(), 0);
    }

    void aGenreBriefSteersTheLyricist() {
        // A genre's songwriting notes ride in the system prompt, between the
        // task and the format it must answer in.
        FakeModel model;
        model.content = songJson();
        Lyricist lyricist({model.url(), QString(), QString()});
        WrittenAnswer answer;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja",
                         [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        }, QStringLiteral("night-city brief, bilingual hooks"));
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);
        QVERIFY2(answer.written.ok, qPrintable(answer.written.error));
        QCOMPARE(model.requests, 1);
        const QString system = model.lastBody().value(QStringLiteral("messages")).toArray()
                                   .at(0).toObject().value(QStringLiteral("content")).toString();
        QVERIFY(system.contains(QStringLiteral("night-city brief, bilingual hooks")));
        QVERIFY(system.indexOf(QStringLiteral("night-city brief")) > system.indexOf(QStringLiteral("genre \"J-Pop\"")));
        QVERIFY(system.indexOf(QStringLiteral("night-city brief")) < system.indexOf(QStringLiteral("Answer with one JSON object")));
    }

    void aGenreWithoutABriefKeepsTheGenericPrompt() {
        FakeModel model;
        model.content = songJson();
        Lyricist lyricist({model.url(), QString(), QString()});
        WrittenAnswer answer;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);
        QVERIFY2(answer.written.ok, qPrintable(answer.written.error));
        const QString system = model.lastBody().value(QStringLiteral("messages")).toArray()
                                   .at(0).toObject().value(QStringLiteral("content")).toString();
        QVERIFY(!system.contains(QStringLiteral("night-city brief")));
    }

    void composeReadsAFencedAnswer() {
        FakeModel model;
        model.content = QStringLiteral("```json\n") + songJson() + QStringLiteral("\n```");
        Lyricist lyricist({model.url(), QString(), QString()});
        WrittenAnswer answer;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);
        QVERIFY2(answer.written.ok, qPrintable(answer.written.error));
        QCOMPARE(answer.written.titleRomaji, QStringLiteral("Yoru ni Kakeru"));
    }

    void composeReportsInvalidJson() {
        FakeModel model;
        model.content = QStringLiteral("Sorry, I can only write in English.");
        Lyricist lyricist({model.url(), QString(), QString()});
        WrittenAnswer answer;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);
        QVERIFY(!answer.written.ok);
        QVERIFY(!answer.written.error.isEmpty());
        QCOMPARE(lyricist.lastError(), answer.written.error);
        // The server answered, so it is there; only its words were unusable.
        QVERIFY(lyricist.reachable());
    }

    void composeReportsAnHttpError() {
        FakeModel model;
        model.answer = FakeModel::Failure;
        Lyricist lyricist({model.url(), QString(), QString()});
        WrittenAnswer answer;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);
        QVERIFY(!answer.written.ok);
        QVERIFY(answer.written.error.contains(QStringLiteral("500")));
        QCOMPARE(lyricist.lastError(), answer.written.error);
        QVERIFY(lyricist.reachable());
    }

    void composeReportsAConnectionThatIsRefused() {
        Lyricist::Config config;
        config.url = QStringLiteral("http://127.0.0.1:%1/v1").arg(unusedPort());
        Lyricist lyricist(config);
        WrittenAnswer answer;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 8000);
        QVERIFY(!answer.written.ok);
        QVERIFY(!answer.written.error.isEmpty());
        QVERIFY(!lyricist.reachable());
        QVERIFY(!lyricist.lastError().isEmpty());
    }

    void composeTimesOutOnASilentServer() {
        FakeModel model;
        model.answer = FakeModel::Silent;
        Lyricist lyricist({model.url(), QString(), QString()});
        lyricist.composeTimeoutMs = 250;
        WrittenAnswer answer;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            answer.called = true;
            answer.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 10000);
        QVERIFY(!answer.written.ok);
        QVERIFY(answer.written.error.contains(QStringLiteral("long"), Qt::CaseInsensitive));
        QCOMPARE(model.requests, 1);
        QVERIFY(!lyricist.reachable());
    }

    void translateTitlePostsTheTitleAndLanguage() {
        FakeModel model;
        model.content = translationJson();
        Lyricist lyricist({model.url(), QStringLiteral("test-key"), QStringLiteral("test-model")});
        lyricist.translateTimeoutMs = 4000;
        TranslatedAnswer answer;
        lyricist.translateTitle(QString::fromUtf8("夜に駆ける"), QStringLiteral("ja"),
                                [&](const Lyricist::Translation &translation) {
            answer.called = true;
            answer.translation = translation;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);
        QVERIFY2(answer.translation.ok, qPrintable(answer.translation.error));
        QCOMPARE(answer.translation.titleRomaji, QStringLiteral("Yoru ni Kakeru"));
        QCOMPARE(answer.translation.titleJa, QString::fromUtf8("夜に駆ける"));
        QCOMPARE(answer.translation.titleEn, QStringLiteral("Racing into the Night"));
        QCOMPARE(model.requests, 1);
        QVERIFY(model.requestLines.first().startsWith(QStringLiteral("POST /v1/chat/completions ")));
        const QString prompt = model.lastBody().value(QStringLiteral("messages")).toArray()
                                   .at(1).toObject().value(QStringLiteral("content")).toString();
        QVERIFY(prompt.contains(QString::fromUtf8("夜に駆ける")));
        QVERIFY(prompt.contains(QStringLiteral("ja")));
        QVERIFY(lyricist.lastError().isEmpty());
    }

    void translateTitleLeavesAnEnglishTitleWithoutASubtitle() {
        // A name that is already English has nothing to put underneath it;
        // the model says so with an empty title_en.
        FakeModel model;
        model.content = QStringLiteral(
            "{\"title_romaji\":\"Night Dancer\",\"title_ja\":\"Night Dancer\",\"title_en\":\"\"}");
        Lyricist lyricist({model.url(), QString(), QString()});
        TranslatedAnswer answer;
        lyricist.translateTitle(QStringLiteral("Night Dancer"), QStringLiteral("ja"),
                                [&](const Lyricist::Translation &translation) {
            answer.called = true;
            answer.translation = translation;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);
        QVERIFY2(answer.translation.ok, qPrintable(answer.translation.error));
        QCOMPARE(answer.translation.titleRomaji, QStringLiteral("Night Dancer"));
        QVERIFY(answer.translation.titleEn.isEmpty());
        QVERIFY(answer.translation.titleJa.isEmpty());
    }

    void translateTitleSkipsVocalizingWithoutARequest() {
        FakeModel model;
        Lyricist lyricist({model.url(), QString(), QString()});
        TranslatedAnswer answer;
        lyricist.translateTitle(QStringLiteral("Mmm mmm mmm"), QStringLiteral("ja"),
                                [&](const Lyricist::Translation &translation) {
            answer.called = true;
            answer.translation = translation;
        });
        // The filter is local and immediate, so the answer is already here.
        QVERIFY(answer.called);
        QVERIFY(!answer.translation.ok);
        QVERIFY(!answer.translation.error.isEmpty());
        QTest::qWait(150);
        QCOMPARE(model.requests, 0);
    }

    void translateTitleSkipsAnEmptyTitle() {
        FakeModel model;
        Lyricist lyricist({model.url(), QString(), QString()});
        TranslatedAnswer answer;
        lyricist.translateTitle(QString(), QStringLiteral("ja"), [&](const Lyricist::Translation &translation) {
            answer.called = true;
            answer.translation = translation;
        });
        QVERIFY(answer.called);
        QVERIFY(!answer.translation.ok);
        QVERIFY(!answer.translation.error.isEmpty());
        QTest::qWait(100);
        QCOMPARE(model.requests, 0);
    }

    void translateTitleFailsWithoutAnEndpoint() {
        TranslatedAnswer answer;
        Lyricist unconfigured;
        unconfigured.translateTitle(QString::fromUtf8("夜に駆ける"), QStringLiteral("ja"),
                                   [&](const Lyricist::Translation &translation) {
            answer.called = true;
            answer.translation = translation;
        });
        QVERIFY(answer.called);
        QVERIFY(!answer.translation.ok);
        QVERIFY(answer.translation.error.contains(QStringLiteral("configured")));
    }

    void translateTitleReportsAnHttpError() {
        FakeModel model;
        model.answer = FakeModel::Failure;
        Lyricist lyricist({model.url(), QString(), QString()});
        TranslatedAnswer answer;
        lyricist.translateTitle(QString::fromUtf8("夜に駆ける"), QStringLiteral("ja"),
                                [&](const Lyricist::Translation &translation) {
            answer.called = true;
            answer.translation = translation;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answer.called, 5000);
        QVERIFY(!answer.translation.ok);
        QVERIFY(answer.translation.error.contains(QStringLiteral("500")));
        QVERIFY(lyricist.reachable());
    }

    void aTurnedOffLyricistDoesNotAskTheModel() {
        QSettings().setValue(QStringLiteral("llm/enabled"), false);
        FakeModel model;
        Lyricist lyricist({model.url(), QString(), QString()});
        QVERIFY(!lyricist.enabled());

        WrittenAnswer composed;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            composed.called = true;
            composed.written = written;
        });
        QVERIFY(composed.called);
        QVERIFY(!composed.written.ok);

        TranslatedAnswer translated;
        lyricist.translateTitle(QString::fromUtf8("夜に駆ける"), QStringLiteral("ja"),
                                [&](const Lyricist::Translation &translation) {
            translated.called = true;
            translated.translation = translation;
        });
        QVERIFY(translated.called);
        QVERIFY(!translated.translation.ok);
        QTest::qWait(150);
        QCOMPARE(model.requests, 0);
    }

    void aGoodAnswerClearsTheLastError() {
        FakeModel model;
        model.answer = FakeModel::Failure;
        Lyricist lyricist({model.url(), QString(), QString()});

        WrittenAnswer failed;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            failed.called = true;
            failed.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(failed.called, 5000);
        QVERIFY(!lyricist.lastError().isEmpty());

        model.answer = FakeModel::Song;
        WrittenAnswer succeeded;
        lyricist.compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            succeeded.called = true;
            succeeded.written = written;
        });
        QTRY_VERIFY_WITH_TIMEOUT(succeeded.called, 5000);
        QVERIFY2(succeeded.written.ok, qPrintable(succeeded.written.error));
        QVERIFY(lyricist.lastError().isEmpty());
    }

    void destroyingTheLyricistMidRequestIsSafe() {
        FakeModel model;
        model.delayMs = 400;
        auto *lyricist = new Lyricist({model.url(), QString(), QString()});
        int calls = 0;
        lyricist->compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &) { ++calls; });
        QTRY_COMPARE_WITH_TIMEOUT(model.requests, 1, 5000);
        delete lyricist;
        // The answer arrives to a socket whose client has gone: nothing may
        // crash and no one may be called.
        QTest::qWait(700);
        QCOMPARE(calls, 0);
    }

    void destroyingTheLyricistInsideItsCallbackIsSafe() {
        FakeModel model;
        auto *lyricist = new Lyricist({model.url(), QString(), QString()});
        bool called = false;
        lyricist->compose("J-Pop", "vocal j-pop song", "ja", [&](const Lyricist::Written &written) {
            called = written.ok;
            delete lyricist;
        });
        QTRY_VERIFY_WITH_TIMEOUT(called, 5000);
        // The reply and its handler outlive the object for an instant; the
        // event loop has to survive cleaning that up.
        QTest::qWait(300);
    }

    // Last, because it takes the settings out of the test folder and back.
    void outsideTestModeTheDefaultIsThisMachineOnly() {
        // Nothing here reads or writes the user's own settings: both scopes
        // are pointed at an empty folder for the length of the test.
        {
            SettingsSandbox sandbox;
            QVERIFY(sandbox.folder.isValid());
            QVERIFY(QSettings().fileName().startsWith(sandbox.folder.path()));

            Lyricist defaults;
            QCOMPARE(defaults.endpoint(), defaultEndpoint);
            QCOMPARE(defaults.model(), defaultModel);
            QVERIFY(defaults.configured());

            // The environment, then the settings, name the endpoint when they can.
            qputenv("FLOWTUNES_LLM_URL", "http://127.0.0.1:11436/from-environment/v1");
            Lyricist fromEnvironment;
            QCOMPARE(fromEnvironment.endpoint(), QStringLiteral("http://127.0.0.1:11436/from-environment/v1"));
            qunsetenv("FLOWTUNES_LLM_URL");

            QSettings().setValue(QStringLiteral("llm/url"), QStringLiteral("http://127.0.0.1:11436/from-settings/v1"));
            Lyricist fromSettings;
            QCOMPARE(fromSettings.endpoint(), QStringLiteral("http://127.0.0.1:11436/from-settings/v1"));

            // An endpoint elsewhere, named by the settings or the environment,
            // is not used unless the owner says it may be.
            QSettings().setValue(QStringLiteral("llm/url"), QStringLiteral("http://192.0.2.1:1234/v1"));
            Lyricist remote;
            QVERIFY(remote.endpoint().isEmpty());
            QVERIFY(!remote.configured());
            QVERIFY(remote.lastError().contains(QStringLiteral("machine")));

            qputenv("FLOWTUNES_LLM_ALLOW_REMOTE", "1");
            Lyricist allowed;
            QCOMPARE(allowed.endpoint(), QStringLiteral("http://192.0.2.1:1234/v1"));
            qunsetenv("FLOWTUNES_LLM_ALLOW_REMOTE");

            // A URL handed in on purpose is the owner's own decision.
            Lyricist::Config config;
            config.url = QStringLiteral("http://192.0.2.1:1234/v1");
            Lyricist explicitRemote(config);
            QCOMPARE(explicitRemote.endpoint(), config.url);
        }
        // The test folder is back for whatever runs next.
        QVERIFY(QSettings().fileName().startsWith(
            QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)));
    }
};

QTEST_GUILESS_MAIN(LyricistTests)

#include "unit_lyricist.moc"
