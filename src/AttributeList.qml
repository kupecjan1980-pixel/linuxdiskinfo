import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The S.M.A.R.T. table. NVMe drives have no normalized values or
// thresholds, only their health log, so they get fewer columns.
Rectangle {
    id: list
    property var rows: []
    property bool nvme: false
    // SD cards and USB flash drives: facts about them instead of S.M.A.R.T.
    property bool flash: false

    color: win.c.listBg1
    opacity: win.anime ? 0.94 : 1
    border.color: win.c.listLine1
    radius: Math.min(3, theme.radius)
    clip: true

    readonly property var columns: flash
        ? [{ key: "id", title: qsTr("ID"), width: 44 }, { key: "name", title: qsTr("Property"), width: -1 },
           { key: "raw", title: qsTr("Value"), width: Math.round(width * 0.58) }]
        : nvme
        ? [{ key: "id", title: qsTr("ID"), width: 44 }, { key: "name", title: qsTr("Attribute Name"), width: -1 },
           { key: "raw", title: qsTr("Raw Values"), width: 200 }]
        : [{ key: "id", title: qsTr("ID"), width: 44 }, { key: "name", title: qsTr("Attribute Name"), width: -1 },
           { key: "current", title: qsTr("Current"), width: 66 }, { key: "worst", title: qsTr("Worst"), width: 66 },
           { key: "threshold", title: qsTr("Threshold"), width: 76 }, { key: "raw", title: qsTr("Raw Values"), width: 130 }]

    function columnWidth(col, total) {
        if (col.width > 0) return col.width
        let fixed = 22
        for (const c of columns) if (c.width > 0) fixed += c.width
        return Math.max(120, total - fixed)
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            color: win.c.listBg2
            Row {
                anchors.fill: parent
                Item { width: 22; height: parent.height }
                Repeater {
                    model: list.columns
                    Label {
                        required property var modelData
                        width: list.columnWidth(modelData, list.width)
                        height: 24
                        leftPadding: 4
                        rightPadding: 6
                        verticalAlignment: Text.AlignVCenter
                        horizontalAlignment: modelData.key === "name" || modelData.key === "id" ? Text.AlignLeft : Text.AlignRight
                        text: modelData.title
                        font.pixelSize: 12
                        font.bold: true
                        color: win.c.listText2
                        elide: Text.ElideRight
                    }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: win.c.listLine1 }
        }

        ListView {
            id: view
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: list.rows
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: rowItem
                required property var modelData
                required property int index
                width: view.width
                height: 22
                color: index % 2 ? win.c.listBg2 : win.c.listBg1
                Row {
                    anchors.fill: parent
                    Item {
                        width: 22; height: parent.height
                        Rectangle {
                            anchors.centerIn: parent
                            width: 10; height: 10; radius: 5
                            color: win.statusColor(rowItem.modelData.status)
                        }
                    }
                    Repeater {
                        model: list.columns
                        Label {
                            required property var modelData
                            width: list.columnWidth(modelData, list.width)
                            height: 22
                            leftPadding: 4
                            rightPadding: 6
                            verticalAlignment: Text.AlignVCenter
                            horizontalAlignment: modelData.key === "name" || modelData.key === "id" ? Text.AlignLeft : Text.AlignRight
                            text: {
                                const v = rowItem.modelData[modelData.key]
                                return v === undefined || v === null ? "" : String(v)
                            }
                            font.pixelSize: 12
                            font.family: modelData.key === "name" ? Qt.application.font.family : "monospace"
                            color: win.c.listText1
                            elide: Text.ElideRight
                            ToolTip.visible: truncated && cellHover.hovered
                            ToolTip.text: text
                            ToolTip.delay: 300
                            HoverHandler { id: cellHover }
                        }
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: win.c.listLine2 }
            }
        }
    }
}
