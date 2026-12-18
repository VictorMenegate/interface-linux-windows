import QtQuick
QtObject {
    enum Flags { Untracked = 0, Audio = 1, Video = 2, Stream = 4, Source = 8, Sink = 16,
                 AudioSource = 9, AudioSink = 17, VideoSource = 10, AudioInStream = 21, AudioOutStream = 13 }
}
