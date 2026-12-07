#include "lyricist.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>
#include <initializer_list>

namespace {

// This machine's own model, on the loopback a local llama-server listens on.
// Nothing here needs a key, and nothing here leaves the computer.
const QString defaultUrl = QStringLiteral("http://127.0.0.1:11436/v1");
const QString defaultModel = QStringLiteral("local");

// A value given on purpose wins over the environment, which wins over the
// settings, which win over what this machine serves by default.
QString chosen(const QString &given, const char *variable, const QString &stored, const QString &fallback)
{
    const QString asked = given.trimmed();
    if (!asked.isEmpty())
        return asked;
    const QString environment = qEnvironmentVariable(variable).trimmed();
    if (!environment.isEmpty())
        return environment;
    const QString kept = stored.trimmed();
    if (!kept.isEmpty())
        return kept;
    return fallback;
}

// Whether an endpoint is this machine: localhost, a 127/8 address, or ::1.
// A name that merely starts with "127." is not an address.
bool isLoopback(const QString &url)
{
    const QUrl parsed(url);
    if (parsed.scheme() != QStringLiteral("http") && parsed.scheme() != QStringLiteral("https"))
        return false;
    const QString host = parsed.host().toLower();
    if (host == QStringLiteral("localhost") || host == QStringLiteral("::1"))
        return true;
    const QStringList parts = host.split('.');
    if (parts.size() != 4 || parts.first() != QStringLiteral("127"))
        return false;
    for (const QString &part : parts) {
        bool number = false;
        const int value = part.toInt(&number);
        if (!number || value < 0 || value > 255)
            return false;
    }
    return true;
}

QString completionUrl(const QString &base)
{
    if (base.endsWith(QStringLiteral("/chat/completions")))
        return base;
    return base + QStringLiteral("/chat/completions");
}

QJsonObject chatRequest(const QString &model, const QString &system, const QString &user,
                        double temperature, int maxTokens)
{
    QJsonObject systemMessage;
    systemMessage["role"] = QStringLiteral("system");
    systemMessage["content"] = system;
    QJsonObject userMessage;
    userMessage["role"] = QStringLiteral("user");
    userMessage["content"] = user;
    QJsonObject request;
    request["model"] = model;
    request["messages"] = QJsonArray{systemMessage, userMessage};
    request["temperature"] = temperature;
    request["max_tokens"] = maxTokens;
    // A reasoning model on this machine spends three quarters of the token
    // ceiling thinking before it writes; a low effort asks it to think less
    // and leaves more of the ceiling for the song itself.
    request["reasoning_effort"] = QStringLiteral("low");
    request["stream"] = false;
    return request;
}

QNetworkReply *post(QNetworkAccessManager &network, const QString &base, const QString &key,
                    const QJsonObject &body, int timeoutMs)
{
    QNetworkRequest request(QUrl(completionUrl(base)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    // A local model needs no key, and an empty one is not sent as "Bearer ".
    if (!key.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + key.toUtf8());
    // A server that has stopped answering fails the request rather than
    // hanging the tune.
    request.setTransferTimeout(timeoutMs);
    return network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
}

// What the model itself wrote, inside the chat completion's envelope. Some
// servers still answer in the older `choices[0].text`.
QString contentOf(const QByteArray &body)
{
    const QJsonObject root = QJsonDocument::fromJson(body).object();
    const QJsonArray choices = root.value(QStringLiteral("choices")).toArray();
    if (choices.isEmpty())
        return {};
    const QJsonObject choice = choices.first().toObject();
    const QJsonValue content = choice.value(QStringLiteral("message")).toObject().value(QStringLiteral("content"));
    if (content.isString())
        return content.toString();
    if (content.isArray()) {
        QString joined;
        for (const QJsonValue &part : content.toArray()) {
            const QString text = part.toObject().value(QStringLiteral("text")).toString();
            if (text.isEmpty())
                continue;
            if (!joined.isEmpty())
                joined += '\n';
            joined += text;
        }
        return joined;
    }
    return choice.value(QStringLiteral("text")).toString();
}

// The object at `start`, ending where its braces balance, and none if that
// text is not JSON. Quoted braces are part of a string, not structure.
QJsonObject objectAt(const QString &text, qsizetype start)
{
    int depth = 0;
    bool quoted = false;
    bool escaped = false;
    for (qsizetype i = start; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (quoted) {
            if (escaped)
                escaped = false;
            else if (c == '\\')
                escaped = true;
            else if (c == '"')
                quoted = false;
            continue;
        }
        if (c == '"') {
            quoted = true;
        } else if (c == '{') {
            ++depth;
        } else if (c == '}') {
            --depth;
            if (depth == 0) {
                const QJsonDocument document = QJsonDocument::fromJson(text.mid(start, i - start + 1).toUtf8());
                return document.isObject() ? document.object() : QJsonObject();
            }
        }
    }
    return {};
}

QJsonObject jsonIn(const QString &raw)
{
    const QJsonDocument whole = QJsonDocument::fromJson(raw.trimmed().toUtf8());
    if (whole.isObject())
        return whole.object();
    // A fence, a sentence before the answer, or both: the first brace that
    // opens a complete object is the answer.
    for (qsizetype i = raw.indexOf('{'); i >= 0; i = raw.indexOf('{', i + 1)) {
        const QJsonObject found = objectAt(raw, i);
        if (!found.isEmpty())
            return found;
    }
    return {};
}

// A body that is already the song or title JSON, without the chat envelope.
QJsonObject answerObject(const QByteArray &httpBody)
{
    const QString content = contentOf(httpBody);
    if (!content.isEmpty()) {
        const QJsonObject answer = jsonIn(content);
        if (!answer.isEmpty())
            return answer;
    }
    return jsonIn(QString::fromUtf8(httpBody));
}

QString firstString(const QJsonObject &object, std::initializer_list<const char *> keys)
{
    for (const char *key : keys) {
        const QJsonValue value = object.value(QString::fromLatin1(key));
        if (!value.isString())
            continue;
        const QString text = value.toString().trimmed();
        if (!text.isEmpty())
            return text;
    }
    return {};
}

// A line that is only a section tag is directions, not something sung.
bool isSectionTag(const QString &line)
{
    const QString text = line.trimmed();
    if (text.size() < 2)
        return false;
    const QChar first = text.at(0);
    const QChar last = text.at(text.size() - 1);
    return (first == '[' && last == ']')
           || (first == QChar(ushort(0x3010)) && last == QChar(ushort(0x3011)))
           || (first == '(' && last == ')')
           || (first == QChar(ushort(0xff08)) && last == QChar(ushort(0xff09)));
}

int sungLines(const QString &lyrics)
{
    int count = 0;
    for (const QString &line : lyrics.split('\n')) {
        const QString text = line.trimmed();
        if (text.isEmpty() || isSectionTag(text))
            continue;
        for (const QChar c : text) {
            if (c.isLetterOrNumber()) {
                ++count;
                break;
            }
        }
    }
    return count;
}

QString languageName(const QString &language)
{
    const QString code = language.trimmed().toLower();
    if (code == QStringLiteral("ja") || code == QStringLiteral("jp"))
        return QStringLiteral("Japanese");
    if (code == QStringLiteral("ko"))
        return QStringLiteral("Korean");
    if (code == QStringLiteral("zh"))
        return QStringLiteral("Chinese");
    if (code == QStringLiteral("es"))
        return QStringLiteral("Spanish");
    if (code == QStringLiteral("fr"))
        return QStringLiteral("French");
    if (code == QStringLiteral("de"))
        return QStringLiteral("German");
    if (code == QStringLiteral("it"))
        return QStringLiteral("Italian");
    if (code == QStringLiteral("pt"))
        return QStringLiteral("Portuguese");
    if (code == QStringLiteral("en"))
        return QStringLiteral("English");
    if (code.isEmpty())
        return QStringLiteral("the genre's own language");
    return language.trimmed();
}

QString spokenLanguage(const QString &language)
{
    const QString name = languageName(language);
    if (language.trimmed().isEmpty())
        return name;
    return name + QStringLiteral(" (") + language.trimmed() + ')';
}

// The server's own words when it gave any, so a diagnosis is not just a code.
QString errorText(QNetworkReply *reply, int status, const QByteArray &body)
{
    if (status >= 400) {
        const QString detail = QJsonDocument::fromJson(body).object()
                                   .value(QStringLiteral("error")).toObject()
                                   .value(QStringLiteral("message")).toString().trimmed();
        return detail.isEmpty() ? QStringLiteral("The language model answered HTTP %1.").arg(status)
                                : QStringLiteral("The language model answered HTTP %1: %2").arg(status).arg(detail);
    }
    const QNetworkReply::NetworkError error = reply->error();
    if (error == QNetworkReply::TimeoutError || error == QNetworkReply::OperationCanceledError)
        return QStringLiteral("The language model took too long to answer.");
    return reply->errorString();
}

} // namespace

Lyricist::Lyricist(const Config &config, QObject *parent)
    : QObject(parent)
{
    QSettings settings;
    m_enabled = settings.value(QStringLiteral("llm/enabled"), true).toBool();
    m_allGenres = settings.value(QStringLiteral("llm/allGenres"), false).toBool();
    m_key = chosen(config.key, "FLOWTUNES_LLM_KEY", settings.value(QStringLiteral("llm/key")).toString(), QString());
    m_model = chosen(config.model, "FLOWTUNES_LLM_MODEL", settings.value(QStringLiteral("llm/model")).toString(),
                     defaultModel);

    // A unit test that hands in no endpoint gets none, whatever the
    // environment or the settings say: the model on this desktop is never
    // disturbed by a test.
    if (QStandardPaths::isTestModeEnabled() && config.url.isEmpty())
        return;

    m_url = chosen(config.url, "FLOWTUNES_LLM_URL", settings.value(QStringLiteral("llm/url")).toString(), defaultUrl);
    while (m_url.endsWith('/'))
        m_url.chop(1);

    // An endpoint on another machine named by the environment or the
    // settings is refused unless the owner opens the door on purpose. One
    // handed in by code is already that decision.
    if (config.url.isEmpty() && !isLoopback(m_url)
        && qEnvironmentVariable("FLOWTUNES_LLM_ALLOW_REMOTE") != QStringLiteral("1")) {
        m_lastError = QStringLiteral("The language model endpoint is not on this machine.");
        m_url.clear();
    }
}

void Lyricist::setEnabled(bool enabled)
{
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    QSettings().setValue(QStringLiteral("llm/enabled"), enabled);
    emit changed();
}

void Lyricist::setAllGenres(bool allGenres)
{
    if (allGenres == m_allGenres)
        return;
    m_allGenres = allGenres;
    QSettings().setValue(QStringLiteral("llm/allGenres"), allGenres);
    emit changed();
}

void Lyricist::compose(const QString &genreName, const QString &caption, const QString &language,
                       std::function<void(const Written &)> done, const QString &brief)
{
    const auto refuse = [this, &done](const QString &why) {
        Written written;
        written.error = why;
        if (m_lastError != why) {
            m_lastError = why;
            emit changed();
        }
        if (done)
            done(written);
    };
    if (!m_enabled)
        return refuse(QStringLiteral("AI lyrics are turned off."));
    if (!configured())
        return refuse(m_lastError.isEmpty() ? QStringLiteral("No language model is configured.") : m_lastError);

    QString system = QStringLiteral(
        "You write original lyrics for a music generator. Write a song in %1 in the genre \"%2\".\n")
        .arg(spokenLanguage(language), genreName.trimmed().isEmpty() ? QStringLiteral("music") : genreName);
    // A genre with songwriting notes of its own gets them between the task
    // and the format it must answer in.
    if (!brief.trimmed().isEmpty())
        system += QStringLiteral("\n%1\n").arg(brief.trimmed());
    system += QStringLiteral(
        "Answer with one JSON object and nothing else, with exactly these string keys:\n"
        "\"title_romaji\": the title in Hepburn romaji, Latin letters only,\n"
        "\"title_ja\": the title in the song's own script,\n"
        "\"title_en\": a natural English translation of the title,\n"
        "\"lyrics_romaji\": the whole song in Hepburn romaji, one sung line per line, with section tags "
        "such as [Verse 1] and [Chorus] alone on their lines,\n"
        "\"lyrics_ja\": the same song in its own script, with the same line breaks and tags.\n"
        "Write at least sixteen sung lines, with verses, a chorus and a bridge. The words must be your own. "
        "Never explain, never translate the lyrics into English, and never use markdown.");

    const QString user = QStringLiteral("Genre: %1\nThe music sounds like: %2\nLanguage: %3\nWrite the song now.")
        .arg(genreName.trimmed().isEmpty() ? QStringLiteral("music") : genreName,
             caption.trimmed().isEmpty() ? QStringLiteral("a song") : caption,
             spokenLanguage(language));

    QNetworkReply *reply = post(m_network, m_url, m_key, chatRequest(m_model, system, user, 0.9, 6400),
                                composeTimeoutMs);
    QPointer<Lyricist> self(this);
    connect(reply, &QNetworkReply::finished, this, [self, reply, done = std::move(done)] {
        // A timed-out reply is closed; there is nothing to read from it.
        const QByteArray body = reply->isOpen() ? reply->readAll() : QByteArray();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError error = reply->error();
        const QString networkError = error == QNetworkReply::NoError ? QString() : errorText(reply, status, body);
        reply->deleteLater();
        if (!self)
            return;

        // A server that answered at all is there, even when it answered badly.
        const bool reachable = status != 0 || error == QNetworkReply::NoError;
        if (self->m_reachable != reachable) {
            self->m_reachable = reachable;
            emit self->changed();
            // A slot may have closed the window and taken this with it.
            if (!self)
                return;
        }

        Written written;
        if (error != QNetworkReply::NoError)
            written.error = networkError;
        else
            written = parseWritten(body);

        const QString failure = written.ok ? QString() : written.error;
        if (self->m_lastError != failure) {
            self->m_lastError = failure;
            emit self->changed();
            if (!self)
                return;
        }
        if (done)
            done(written);
    });
}

void Lyricist::translateTitle(const QString &title, const QString &language,
                              std::function<void(const Translation &)> done)
{
    const auto refuse = [this, &done](const QString &why) {
        Translation translation;
        translation.error = why;
        if (m_lastError != why) {
            m_lastError = why;
            emit changed();
        }
        if (done)
            done(translation);
    };
    if (!m_enabled)
        return refuse(QStringLiteral("AI lyrics are turned off."));
    if (!configured())
        return refuse(m_lastError.isEmpty() ? QStringLiteral("No language model is configured.") : m_lastError);
    const QString name = title.trimmed();
    if (name.isEmpty())
        return refuse(QStringLiteral("The tune has no title to translate."));
    // No words to translate: no request leaves the machine for this one.
    if (looksLikeVocalizing(name))
        return refuse(QStringLiteral("The title is only vocalizing."));

    const QString system = QStringLiteral(
        "You translate song titles for a local music player. Answer with one JSON object and nothing else, "
        "with exactly these string keys:\n"
        "\"title_romaji\": the title in Hepburn romaji, Latin letters only,\n"
        "\"title_ja\": the title in Japanese if it is Japanese, otherwise the title as written,\n"
        "\"title_en\": a natural English translation of the title.\n"
        "If the title is already English, or is only vocalizing such as \"Mmm mmm mmm\", set title_en to an "
        "empty string. Never explain, and never use markdown.");
    const QString user = QStringLiteral("Title: %1\nLanguage: %2")
        .arg(name, language.trimmed().isEmpty() ? QStringLiteral("unknown") : language.trimmed());

    QNetworkReply *reply = post(m_network, m_url, m_key, chatRequest(m_model, system, user, 0.2, 1600),
                                translateTimeoutMs);
    QPointer<Lyricist> self(this);
    connect(reply, &QNetworkReply::finished, this, [self, reply, name, done = std::move(done)] {
        const QByteArray body = reply->isOpen() ? reply->readAll() : QByteArray();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError error = reply->error();
        const QString networkError = error == QNetworkReply::NoError ? QString() : errorText(reply, status, body);
        reply->deleteLater();
        if (!self)
            return;

        const bool reachable = status != 0 || error == QNetworkReply::NoError;
        if (self->m_reachable != reachable) {
            self->m_reachable = reachable;
            emit self->changed();
            if (!self)
                return;
        }

        Translation translation;
        if (error != QNetworkReply::NoError)
            translation.error = networkError;
        else
            translation = parseTranslation(body);

        if (translation.ok) {
            // A name with no romaji of its own keeps the one it had; an
            // "English" that is the title itself is not a translation.
            if (translation.titleRomaji.isEmpty())
                translation.titleRomaji = name;
            if (!translation.titleEn.isEmpty() && translation.titleEn.compare(name, Qt::CaseInsensitive) == 0)
                translation.titleEn.clear();
        }

        const QString failure = translation.ok ? QString() : translation.error;
        if (self->m_lastError != failure) {
            self->m_lastError = failure;
            emit self->changed();
            if (!self)
                return;
        }
        if (done)
            done(translation);
    });
}

QJsonObject Lyricist::extractJson(const QString &raw)
{
    return jsonIn(raw);
}

bool Lyricist::containsJapanese(const QString &text)
{
    for (const QChar c : text) {
        const ushort unit = c.unicode();
        if ((unit >= 0x3040 && unit <= 0x30ff)   // hiragana and katakana
            || (unit >= 0x31f0 && unit <= 0x31ff) // katakana phonetic extensions
            || (unit >= 0x3400 && unit <= 0x4dbf) // CJK extension A
            || (unit >= 0x4e00 && unit <= 0x9fff) // CJK unified ideographs
            || (unit >= 0xf900 && unit <= 0xfaff) // CJK compatibility ideographs
            || (unit >= 0xff66 && unit <= 0xff9d) // halfwidth katakana
            || unit == 0x3005 || unit == 0x3007)  // 々 and 〇
            return true;
    }
    return false;
}

bool Lyricist::looksLikeVocalizing(const QString &text)
{
    // Syllables a voice holds when there are no words: only these, and at
    // least one, means there is nothing to translate.
    static const QSet<QString> fillers = {
        QStringLiteral("m"),    QStringLiteral("mm"),   QStringLiteral("mmm"),  QStringLiteral("mmmm"),
        QStringLiteral("hmm"),  QStringLiteral("hm"),   QStringLiteral("uh"),   QStringLiteral("ah"),
        QStringLiteral("aah"),  QStringLiteral("oh"),   QStringLiteral("ooh"),  QStringLiteral("oooh"),
        QStringLiteral("whoa"), QStringLiteral("woah"), QStringLiteral("la"),   QStringLiteral("na"),
        QStringLiteral("da"),   QStringLiteral("dum"),  QStringLiteral("di"),   QStringLiteral("doo"),
        QStringLiteral("do"),   QStringLiteral("hey"),  QStringLiteral("yeah"), QStringLiteral("ya"),
        QStringLiteral("eh"),   QStringLiteral("ho"),   QStringLiteral("hoo"),  QStringLiteral("ay"),
        QStringLiteral("ha"),   QStringLiteral("hah"),  QStringLiteral("wah"),  QStringLiteral("wee"),
        QStringLiteral("ahh"),  QStringLiteral("ohh"),  QStringLiteral("oohh"), QStringLiteral("woo"),
        QStringLiteral("wooo"), QStringLiteral("hmmm"), QStringLiteral("lalala"), QStringLiteral("nanana"),
    };
    if (containsJapanese(text))
        return false;
    static const QRegularExpression wordBreaks(QStringLiteral("[^\\p{L}\\p{N}]+"));
    const QStringList words = text.toLower().split(wordBreaks, Qt::SkipEmptyParts);
    if (words.isEmpty())
        return false;
    for (const QString &word : words)
        if (!fillers.contains(word))
            return false;
    return true;
}

Lyricist::Written Lyricist::parseWritten(const QByteArray &httpBody)
{
    Written written;
    const QJsonObject json = answerObject(httpBody);
    if (json.isEmpty()) {
        written.error = QStringLiteral("The language model did not answer with song JSON.");
        return written;
    }
    written.titleRomaji = firstString(json, {"title_romaji", "titleRomaji", "title"});
    written.titleJa = firstString(json, {"title_ja", "titleJa"});
    written.titleEn = firstString(json, {"title_en", "titleEn"});
    written.lyricsRomaji = firstString(json, {"lyrics_romaji", "lyricsRomaji", "lyrics"});
    written.lyricsJa = firstString(json, {"lyrics_ja", "lyricsJa"});
    // A model that answered only in its own script still wrote a title the
    // player can show.
    if (written.titleRomaji.isEmpty())
        written.titleRomaji = written.titleJa;
    if (written.titleRomaji.isEmpty()) {
        written.error = QStringLiteral("The language model wrote no title.");
        return written;
    }
    // A model that answered only in its own script still wrote words the
    // music model can sing.
    if (written.lyricsRomaji.isEmpty())
        written.lyricsRomaji = written.lyricsJa;
    if (written.lyricsRomaji.isEmpty()) {
        written.error = QStringLiteral("The language model wrote no lyrics.");
        return written;
    }
    const int sung = sungLines(written.lyricsRomaji);
    if (sung < 4) {
        written.error = QStringLiteral("The language model wrote only %1 sung lines.").arg(sung);
        return written;
    }
    // The same name again is not a translation, and a Japanese title that is
    // the romaji itself has no separate script to show.
    if (!written.titleEn.isEmpty() && written.titleEn.compare(written.titleRomaji, Qt::CaseInsensitive) == 0)
        written.titleEn.clear();
    if (!written.titleJa.isEmpty()
        && (written.titleJa.compare(written.titleRomaji, Qt::CaseInsensitive) == 0
            || written.titleJa.compare(written.titleEn, Qt::CaseInsensitive) == 0))
        written.titleJa.clear();
    written.ok = true;
    return written;
}

Lyricist::Translation Lyricist::parseTranslation(const QByteArray &httpBody)
{
    Translation translation;
    const QJsonObject json = answerObject(httpBody);
    if (json.isEmpty()) {
        translation.error = QStringLiteral("The language model did not answer with title JSON.");
        return translation;
    }
    translation.titleRomaji = firstString(json, {"title_romaji", "titleRomaji"});
    translation.titleJa = firstString(json, {"title_ja", "titleJa"});
    translation.titleEn = firstString(json, {"title_en", "titleEn"});
    // The same name again is not a translation, and a Japanese title that is
    // the romaji itself has no separate script to show.
    if (!translation.titleEn.isEmpty() && translation.titleEn.compare(translation.titleRomaji, Qt::CaseInsensitive) == 0)
        translation.titleEn.clear();
    if (!translation.titleJa.isEmpty()
        && (translation.titleJa.compare(translation.titleRomaji, Qt::CaseInsensitive) == 0
            || translation.titleJa.compare(translation.titleEn, Qt::CaseInsensitive) == 0))
        translation.titleJa.clear();
    if (translation.titleRomaji.isEmpty() && translation.titleJa.isEmpty() && translation.titleEn.isEmpty()) {
        translation.error = QStringLiteral("The language model found no title in its answer.");
        return translation;
    }
    translation.ok = true;
    return translation;
}
