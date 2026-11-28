#include "backend.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>

Backend::Backend(const Places &places, QObject *parent)
    : QObject(parent),
      m_models(places.engineState, places.engineKey, places.engineCommand, places.meminfo),
      m_playlists(places.musicFolder),
      m_lyricist({places.llmUrl, places.llmKey, places.llmModel}),
      m_flow(&m_models, places.musicFolder, nullptr, &m_playlists, &m_lyricist),
      m_mpris(&m_flow) {}

QString Backend::sinkForMonitor(const QString &monitor) {
    // On a machine with no compositor there is nothing to ask, and the tests
    // draw the window offscreen: keep the default there.
    if (monitor.isEmpty() || QGuiApplication::platformName().contains("offscreen"))
        return {};
    // The ELD read is a few processes deep; asking once per monitor change and
    // holding the answer for a moment costs nothing and keeps playback smooth.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (monitor == m_sinkMonitor && now - m_sinkAsked < 5000)
        return m_sinkName;
    QString sink;
    const QString command = QStandardPaths::findExecutable("hypr-audio-follow");
    if (!command.isEmpty()) {
        QProcess ask;
        ask.start(command, {"--sink-for-monitor", monitor});
        if (ask.waitForFinished(600) && ask.exitStatus() == QProcess::NormalExit && ask.exitCode() == 0)
            sink = QString::fromUtf8(ask.readAllStandardOutput()).trimmed();
    }
    m_sinkMonitor = monitor;
    m_sinkName = sink;
    m_sinkAsked = now;
    return sink;
}
