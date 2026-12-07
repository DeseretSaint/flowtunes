#pragma once

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <functional>

// The words of a song before the music model sings them, and the English under
// a name that isn't in Latin letters. It speaks the OpenAI-compatible
// `/chat/completions` that a model on this machine serves, so nothing leaves
// the computer: the default endpoint is a loopback llama-server, and an
// endpoint elsewhere is only used when it was configured on purpose.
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
    // An endpoint handed in on purpose; anything empty is asked of the
    // environment, then the settings, then this machine's own model.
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

    // A model that has stopped answering fails the tune rather than hanging
    // the flow; the two paths wait different lengths. A reasoning model on
    // this machine thinks before it writes, and the keeper's turns queue
    // ahead, so a whole song can take the better part of three minutes.
    int composeTimeoutMs = 180000;
    int translateTimeoutMs = 60000;

    // Writes a song in the genre's language, with the original script, a
    // Hepburn romaji line-for-line, and both titles. `language` is a tag the
    // way a locale writes one ("ja"); an empty one means the genre's own.
    // `brief` carries the genre's songwriting notes of its own, when it has
    // them; empty means the generic prompt stands.
    void compose(const QString &genreName, const QString &caption, const QString &language,
                 std::function<void(const Written &)> done, const QString &brief = {});
    // The romaji and Japanese of a name, and its English. A name that is
    // already English, or only vocalizing, comes back with an empty titleEn.
    void translateTitle(const QString &title, const QString &language,
                        std::function<void(const Translation &)> done);

    // The first JSON object in a text, whether bare, fenced, or wrapped in
    // the prose a model sometimes adds around it.
    static QJsonObject extractJson(const QString &raw);
    static bool containsJapanese(const QString &text);
    // `Mmm mmm mmm`, `Whoa-oh-oh`: a name with nothing in it to translate.
    static bool looksLikeVocalizing(const QString &text);
    // What the model's answer holds, checked: a title and enough sung lines
    // to be a song rather than a fragment.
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
