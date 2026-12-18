import QtQuick
QtObject {
    enum State { Unknown, Charging, Discharging, Empty, FullyCharged, PendingCharge, PendingDischarge }
    function toString(s) { return ["Unknown", "Charging", "Discharging", "Empty", "Fully Charged", "Pending Charge", "Pending Discharge"][s] ?? "Unknown" }
}
