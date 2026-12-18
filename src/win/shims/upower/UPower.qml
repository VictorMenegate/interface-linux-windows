pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Win

// A bateria do Windows com a cara do UPower.
Scope {
    readonly property bool onBattery: WinDesktop.hasBattery && !WinDesktop.charging
    readonly property UPowerDevice displayDevice: bateria
    readonly property QtObject devices: QtObject { readonly property var values: WinDesktop.hasBattery ? [bateria] : [] }
    UPowerDevice {
        id: bateria
        isPresent: WinDesktop.hasBattery
        isLaptopBattery: WinDesktop.hasBattery
        percentage: WinDesktop.batteryPercent
        // 1 = Charging, 2 = Discharging, 4 = FullyCharged
        state: !WinDesktop.hasBattery ? 0 : WinDesktop.charging ? (WinDesktop.batteryPercent >= 0.99 ? 4 : 1) : 2
    }
}
