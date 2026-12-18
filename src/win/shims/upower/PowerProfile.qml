import QtQuick
QtObject {
    enum Profile { PowerSaver, Balanced, Performance }
    function toString(p) { return ["Power Saver", "Balanced", "Performance"][p] ?? "Balanced" }
}
