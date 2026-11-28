import QtQuick
import QtMultimedia

// Plays the tune it's given, and says when it has ended. Loaded only once
// there's a first tune, since Qt Multimedia takes a moment to start.
Item {
    id: root
    property url source
    property bool paused: false
    readonly property int position: player.position
    readonly property int duration: player.duration
    signal ended()
    signal failed(string why)
    // Moved in the tune by a seek, to here.
    signal sought(int position)
    // The sink the music should come out of, named as PipeWire names it: the one
    // of the monitor the window is on, so a window on the Smart M50D plays there
    // while the Odyssey stays quiet. Empty keeps the default output, which is
    // also what a chosen headphone or DAC should keep.
    property string sink: ""

    MediaDevices { id: mediaDevices }

    // The device is chosen when the tune is handed over rather than by a
    // binding: Qt re-opens its stream when the device is set, which is how a
    // window dragged to the other monitor hands the tune to that monitor's sink.
    function useSink() {
        if (sink === "")
            return
        for (const output of mediaDevices.audioOutputs)
            if (String(output.id) === sink) {
                // A QAudioDevice's id reaches QML wrapped, so compare the text.
                if (String(player.audioOutput.device.id) !== sink)
                    player.audioOutput.device = output
                return
            }
    }
    onSinkChanged: useSink()

    function seek(fraction) {
        if (!player.seekable)
            return
        player.position = player.duration * fraction
        root.sought(player.duration * fraction)
    }
    function finish() {
        if (player.mediaStatus === MediaPlayer.EndOfMedia)
            root.ended()
    }
    // The player is given its tune here rather than by a binding, which
    // would hand it over only after this had told the old one to play.
    function sync() {
        useSink()
        if (player.source !== source)
            player.source = source
        if (source.toString() === "")
            player.stop()
        else if (paused)
            player.pause()
        else
            player.play()
    }
    onSourceChanged: sync()
    onPausedChanged: sync()
    Component.onCompleted: sync()

    MediaPlayer {
        id: player
        audioOutput: AudioOutput {}
        // Said once the player is done ending: a next tune handed to it while
        // it's still stopping the last one is stopped along with it.
        onMediaStatusChanged: if (mediaStatus === MediaPlayer.EndOfMedia) Qt.callLater(root.finish)
        onErrorOccurred: (error, errorString) => root.failed(errorString)
    }
}
