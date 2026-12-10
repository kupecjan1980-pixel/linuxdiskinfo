import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Every shortcut, shown with ?.
Rectangle {
    id: overlay
    signal close()
    color: "#cc000000"
    z: 20

    MouseArea { anchors.fill: parent; onClicked: overlay.close() }

    Rectangle {
        anchors.centerIn: parent
        width: grid.implicitWidth + 48
        height: grid.implicitHeight + 80
        radius: theme.radius
        color: "#16161a"
        border.color: "#33ffffff"

        Label {
            id: heading
            x: 24; y: 18
            text: qsTr("Keyboard shortcuts")
            font.pixelSize: 18
            font.bold: true
            color: "white"
        }
        GridLayout {
            id: grid
            anchors.top: heading.bottom
            anchors.topMargin: 14
            x: 24
            columns: 2
            columnSpacing: 24
            rowSpacing: 6
            Repeater {
                model: [
                    ["F5, R, Space", qsTr("Read the drives again")],
                    ["← →, Tab", qsTr("Previous / next drive")],
                    ["1 … 9", qsTr("Go to drive")],
                    ["T", qsTr("Choose a theme")],
                    ["[  ]", qsTr("Previous / next theme")],
                    ["?", qsTr("Show this help")],
                    ["Esc", qsTr("Close")],
                    ["Q", qsTr("Quit")]
                ]
                delegate: Item {
                    required property var modelData
                    Layout.columnSpan: 2
                    implicitWidth: row.implicitWidth
                    implicitHeight: row.implicitHeight
                    Row {
                        id: row
                        spacing: 24
                        Label { width: 120; text: modelData[0]; font.family: "monospace"; color: theme.accent }
                        Label { text: modelData[1]; color: "white" }
                    }
                }
            }
        }
    }
}
