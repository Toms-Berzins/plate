import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 560
    height: 440
    minimumWidth: 460
    minimumHeight: 380
    visible: true
    title: "Plate"
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    readonly property var p: backend.printer
    readonly property bool hasReport: p.gcode_state !== undefined
    readonly property bool active: ["PREPARE", "RUNNING", "PAUSE", "SLICING"].indexOf(p.gcode_state) >= 0
    readonly property int remaining: p.mc_remaining_time || 0
    readonly property color muted: "#8a8a90"
    readonly property color danger: "#e5534b"

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Esc"; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; onActivated: backend.refresh() }

    function number(value) {
        translator.language // Re-render when the language changes.
        return Math.round(value || 0).toLocaleString(Qt.locale(), 'f', 0)
    }

    function stateName(state) {
        switch (state) {
        case "IDLE": return qsTr("Idle")
        case "PREPARE": return qsTr("Preparing")
        case "SLICING": return qsTr("Slicing")
        case "RUNNING": return qsTr("Printing")
        case "PAUSE": return qsTr("Paused")
        case "FINISH": return qsTr("Finished")
        case "FAILED": return qsTr("Failed")
        default: return qsTr("Unknown")
        }
    }

    function statusText() {
        switch (backend.connection) {
        case "online": return qsTr("Online · %1").arg(backend.host)
        case "connecting": return qsTr("Connecting to %1…").arg(backend.host)
        case "offline": return qsTr("Can't reach the printer: %1. Retrying…").arg(backend.message)
        default: return qsTr("Missing printer settings. Put PRINTER_HOST, BAMBU_SERIAL and BAMBU_TOKEN in %1").arg(backend.message)
        }
    }

    function timeLeft() {
        const hours = Math.floor(remaining / 60)
        return hours > 0 ? qsTr("%1 h %2 min left").arg(number(hours)).arg(number(remaining % 60))
                         : qsTr("%1 min left").arg(number(remaining))
    }

    function finishTime() {
        translator.language
        const eta = new Date(Date.now() + remaining * 60000)
        return qsTr("done at %1").arg(eta.toLocaleTimeString(Qt.locale(), Locale.ShortFormat))
    }

    component TempCard: Rectangle {
        id: card
        property string label
        property real current
        property real target
        Layout.fillWidth: true
        implicitHeight: 84
        radius: theme.radius
        color: "#18181b"

        Column {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 4
            Label { text: card.label; color: win.muted; font.pixelSize: 13 }
            RowLayout {
                spacing: 8
                Label { Layout.alignment: Qt.AlignBaseline; text: win.number(card.current) + " °C"; font.pixelSize: 26; font.bold: true }
                Label {
                    Layout.alignment: Qt.AlignBaseline
                    visible: card.target > 0
                    text: "→ " + win.number(card.target) + " °C"
                    color: win.muted
                    font.pixelSize: 15
                }
            }
        }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 28
            spacing: 18

            RowLayout {
                spacing: 8
                Layout.fillWidth: true
                Rectangle {
                    width: 8; height: 8; radius: 4
                    color: backend.connection === "online" ? theme.accent
                         : backend.connection === "connecting" ? win.muted : win.danger
                }
                Label {
                    Layout.fillWidth: true
                    text: win.statusText()
                    color: backend.connection === "online" || backend.connection === "connecting" ? win.muted : win.danger
                    wrapMode: Text.Wrap
                    font.pixelSize: 13
                }
            }

            Label {
                visible: !win.hasReport && backend.connection !== "settings"
                text: qsTr("Waiting for the printer's first report…")
                color: win.muted
                font.pixelSize: 16
            }

            ColumnLayout {
                visible: win.hasReport
                Layout.fillWidth: true
                spacing: 18

                ColumnLayout {
                    spacing: 8
                    Layout.fillWidth: true
                    Label {
                        Layout.fillWidth: true
                        text: p.subtask_name || qsTr("No job")
                        elide: Text.ElideRight
                        font.pixelSize: 24
                        font.bold: true
                    }
                    RowLayout {
                        spacing: 12
                        Rectangle {
                            implicitWidth: stateLabel.implicitWidth + 20
                            implicitHeight: stateLabel.implicitHeight + 8
                            radius: Math.min(4, theme.radius)
                            color: p.gcode_state === "FAILED" ? win.danger : theme.accent
                            Label {
                                id: stateLabel
                                anchors.centerIn: parent
                                text: win.stateName(p.gcode_state)
                                color: p.gcode_state === "FAILED" ? "white" : theme.accentForeground
                                font.pixelSize: 13
                                font.bold: true
                            }
                        }
                        Label {
                            visible: (p.total_layer_num || 0) > 0
                            text: qsTr("Layer %1 of %2").arg(win.number(p.layer_num)).arg(win.number(p.total_layer_num))
                            color: win.muted
                            font.pixelSize: 14
                        }
                    }
                }

                ColumnLayout {
                    spacing: 10
                    Layout.fillWidth: true
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: win.number(p.mc_percent) + " %"
                            font.pixelSize: 44
                            font.bold: true
                        }
                        Item { Layout.fillWidth: true }
                        Column {
                            visible: win.active && win.remaining > 0
                            Layout.alignment: Qt.AlignBottom
                            Label {
                                anchors.right: parent.right
                                text: win.timeLeft()
                                font.pixelSize: 16
                            }
                            Label {
                                anchors.right: parent.right
                                // A paused print has no finish time; the last one would drift into the past.
                                visible: p.gcode_state !== "PAUSE"
                                text: win.finishTime()
                                color: win.muted
                                font.pixelSize: 13
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 10
                        radius: Math.min(4, theme.radius)
                        color: "#232327"
                        Rectangle {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: parent.width * Math.max(0, Math.min(100, p.mc_percent || 0)) / 100
                            radius: parent.radius
                            color: theme.accent
                            Behavior on width { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
                        }
                    }
                }

                RowLayout {
                    spacing: 12
                    Layout.fillWidth: true
                    TempCard { label: qsTr("Nozzle"); current: p.nozzle_temper || 0; target: p.nozzle_target_temper || 0 }
                    TempCard { label: qsTr("Bed"); current: p.bed_temper || 0; target: p.bed_target_temper || 0 }
                }

                Label {
                    visible: (p.print_error || 0) !== 0
                    text: qsTr("Printer error %1").arg((p.print_error || 0).toString(16).toUpperCase())
                    color: win.danger
                    font.pixelSize: 14
                }
            }

            Item { Layout.fillHeight: true }

            Label {
                text: qsTr("? for shortcuts")
                color: win.muted
                font.pixelSize: 12
            }
        }

        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: "#e60e0e10"

            MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }

            Rectangle {
                anchors.centerIn: parent
                width: help.implicitWidth + 48
                height: help.implicitHeight + 48
                radius: theme.radius
                color: "#18181b"

                ColumnLayout {
                    id: help
                    anchors.centerIn: parent
                    spacing: 14
                    Label { text: qsTr("Keyboard shortcuts"); font.pixelSize: 16; font.bold: true }
                    GridLayout {
                        columns: 2
                        columnSpacing: 24
                        rowSpacing: 10
                        Repeater {
                            model: [
                                ["Space", qsTr("Refresh, or reconnect when offline")],
                                ["?", qsTr("Show shortcuts")],
                                ["Q", qsTr("Quit")]
                            ]
                            delegate: Item {
                                required property var modelData
                                Layout.columnSpan: 2
                                Layout.fillWidth: true
                                implicitHeight: row.implicitHeight
                                implicitWidth: row.implicitWidth
                                RowLayout {
                                    id: row
                                    anchors.fill: parent
                                    spacing: 24
                                    Rectangle {
                                        implicitWidth: 64
                                        implicitHeight: key.implicitHeight + 8
                                        radius: Math.min(4, theme.radius)
                                        color: "#2a2a2e"
                                        Label { id: key; anchors.centerIn: parent; text: modelData[0]; font.bold: true }
                                    }
                                    Label { text: modelData[1]; Layout.fillWidth: true }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
