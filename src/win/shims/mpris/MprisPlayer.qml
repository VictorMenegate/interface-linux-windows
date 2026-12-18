import QtQuick
QtObject {
    property string identity; property string desktopEntry; property string dbusName
    property string trackTitle; property string trackArtist; property string trackAlbum; property string trackArtUrl
    property int playbackState: 0; property bool isPlaying: false
    property real position: 0; property real length: 0; property real volume: 1
    property bool canControl: false; property bool canPlay: false; property bool canPause: false
    property bool canTogglePlaying: false; property bool canGoNext: false; property bool canGoPrevious: false
    property bool canSeek: false; property bool positionSupported: false; property bool lengthSupported: false
    property var metadata: ({}); property string uniqueId
    property bool volumeSupported: false; property bool loopSupported: false; property bool shuffleSupported: false
    property int loopState: 0; property bool shuffle: false; property string trackArtists
    function togglePlaying() {} function play() {} function pause() {} function stop() {}
    function next() {} function previous() {} function seek(o) {} function raise() {} function quit() {}
    signal postTrackChanged()
}
