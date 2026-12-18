import QtQuick
QtObject {
    property bool ready: true
    property bool isPresent: false
    property bool isLaptopBattery: false
    property real percentage: 1
    property int state: 0
    property int type: 2
    property real energy: 0
    property real energyCapacity: 0
    property real changeRate: 0
    property real timeToEmpty: 0
    property real timeToFull: 0
    property real healthPercentage: 100
    property bool healthSupported: false
    property string model
    property string nativePath
    property string iconName
}
