import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Every installed skin as a picture; a click switches to it at once.
// Below, the three anime editions can be fetched from CrystalDiskInfo's
// official page.
Popup {
    id: picker
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent.width - 40, 1100)
    height: parent.height - 40
    modal: true
    padding: 14
    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius
    Material.foreground: "#e6e6e6"
    background: Rectangle { color: "#f0141418"; radius: theme.radius; border.color: "#33ffffff" }

    property string edition: ""
    readonly property var editionList: {
        const seen = []
        for (const s of skins.skins) if (seen.indexOf(s.edition) < 0) seen.push(s.edition)
        return seen
    }
    readonly property var filtered: skins.skins.filter(s => edition === "" || s.edition === edition)

    function installed(id) {
        for (const s of skins.skins) if (s.id === id) return true
        return false
    }

    onOpened: {
        for (let i = 0; i < filtered.length; ++i)
            if (filtered[i].id === skins.current) { grid.positionViewAtIndex(i, GridView.Contain); break }
        grid.forceActiveFocus()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            Label { text: qsTr("Themes"); font.pixelSize: 20; font.bold: true }
            Label { text: skins.title; opacity: 0.7; Layout.leftMargin: 8; Layout.fillWidth: true; elide: Text.ElideRight }
            ToolButton { text: "✕"; onClicked: picker.close() }
        }

        Flow {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: [""].concat(picker.editionList)
                Button {
                    required property string modelData
                    text: modelData === "" ? qsTr("All (%1)").arg(skins.skins.length) : modelData
                    flat: picker.edition !== modelData
                    highlighted: picker.edition === modelData
                    onClicked: picker.edition = modelData
                }
            }
        }

        GridView {
            id: grid
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            cellWidth: Math.floor(width / Math.max(1, Math.floor(width / 150)))
            cellHeight: 232
            model: picker.filtered
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            keyNavigationEnabled: true
            Keys.onReturnPressed: picker.close()
            onCurrentIndexChanged: if (activeFocus && currentIndex >= 0) skins.current = picker.filtered[currentIndex].id

            delegate: Item {
                id: cell
                required property var modelData
                required property int index
                width: grid.cellWidth
                height: grid.cellHeight
                readonly property bool active: modelData.id === skins.current

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 5
                    radius: theme.radius
                    color: cell.active ? Qt.rgba(1, 1, 1, 0.12) : hover.hovered ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                    border.color: cell.active ? theme.accent : "transparent"
                    border.width: 2

                    Rectangle {
                        id: frame
                        x: 6; y: 6
                        width: parent.width - 12
                        height: 160
                        radius: Math.min(4, theme.radius)
                        clip: true
                        color: cell.modelData.window
                        Image {
                            anchors.fill: parent
                            source: cell.modelData.thumbnail
                            fillMode: Image.PreserveAspectCrop
                            verticalAlignment: Image.AlignTop
                            asynchronous: true
                            smooth: true
                        }
                        Label {
                            anchors.centerIn: parent
                            visible: cell.modelData.builtin
                            text: "Aa"
                            font.pixelSize: 34
                            color: cell.modelData.text
                        }
                        BusyIndicator {
                            anchors.centerIn: parent
                            visible: !cell.modelData.builtin && cell.modelData.thumbnail === ""
                            running: visible
                        }
                    }
                    Label {
                        anchors.top: frame.bottom
                        anchors.topMargin: 4
                        x: 6
                        width: parent.width - 12
                        // "Original" and "Dark" exist in every edition.
                        text: picker.edition === "" && !cell.modelData.builtin
                              ? cell.modelData.edition + " · " + cell.modelData.title : cell.modelData.title
                        font.pixelSize: 12
                        font.bold: cell.active
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignHCenter
                    }
                    HoverHandler { id: hover }
                    TapHandler {
                        onTapped: { grid.currentIndex = cell.index; skins.current = cell.modelData.id }
                        onDoubleTapped: picker.close()
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#33ffffff" }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Label { text: qsTr("Get anime themes:"); font.bold: true }
            Repeater {
                model: skins.editions
                Button {
                    required property var modelData
                    enabled: !skins.busy
                    text: (picker.installed(modelData.id) ? qsTr("Update %1") : "%1").arg(modelData.title)
                          + "  ·  " + modelData.size
                    onClicked: skins.download(modelData.id)
                }
            }
            Item { Layout.fillWidth: true }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: skins.busy
            Label { text: skins.jobText; Layout.fillWidth: true; elide: Text.ElideRight }
            ProgressBar { Layout.preferredWidth: 220; value: skins.progress; indeterminate: skins.progress < 0 }
            Button { text: qsTr("Cancel"); flat: true; onClicked: skins.cancel() }
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            opacity: 0.6
            font.pixelSize: 11
            text: qsTr("The artwork belongs to Crystal Dew World and its illustrators. It is downloaded from CrystalDiskInfo's official SourceForge page to this computer only. You can also drop a CrystalDiskInfo zip or theme folder on the window. Themes live in %1.").arg(skins.themesDirectory)
        }
    }
}
