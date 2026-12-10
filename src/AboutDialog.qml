import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Version, what changed in it, and the state of updates.
Popup {
    id: about
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(parent.width - 60, 640)
    height: Math.min(parent.height - 60, 620)
    modal: true
    padding: 20
    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius
    Material.foreground: "#e6e6e6"
    background: Rectangle { color: "#f0141418"; radius: theme.radius; border.color: "#33ffffff" }

    // Shows the notes of the versions an update brings instead of this one's.
    property bool showUpdateNotes: false

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        RowLayout {
            Image { source: "qrc:/icon.svg"; sourceSize: Qt.size(56, 56) }
            ColumnLayout {
                spacing: 0
                Label { text: "LinuxDiskInfo Anime Edition"; font.pixelSize: 20; font.bold: true }
                Label { text: qsTr("Version %1 · drive database %2").arg(updater.current).arg(updater.databaseVersion); opacity: 0.7 }
            }
            Item { Layout.fillWidth: true }
            ToolButton { text: "✕"; onClicked: about.close() }
        }

        Label {
            text: about.showUpdateNotes ? qsTr("What's new in %1").arg(updater.latest) : qsTr("What's new in %1").arg(updater.current)
            font.bold: true
            font.pixelSize: 15
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            Label {
                width: about.availableWidth - 12
                text: about.showUpdateNotes ? updater.notes : updater.currentNotes
                textFormat: Text.MarkdownText
                wrapMode: Text.WordWrap
                onLinkActivated: link => Qt.openUrlExternally(link)
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: "#33ffffff" }

        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: {
                    switch (updater.state) {
                    case "checking": return qsTr("Looking for updates…")
                    case "uptodate": return qsTr("This is the newest version.")
                    case "available": return updater.canInstall ? qsTr("Version %1 is available.").arg(updater.latest)
                                                                : qsTr("Version %1 is available. Update the package to get it.").arg(updater.latest)
                    case "downloading": return qsTr("Downloading %1… %2 %").arg(updater.latest).arg(Math.round(updater.progress * 100))
                    case "installed": return qsTr("Version %1 is installed. Restart to use it.").arg(updater.latest)
                    case "error": return qsTr("Update failed: %1").arg(updater.message)
                    default: return ""
                    }
                }
            }
            Button { text: qsTr("Check now"); flat: true; visible: ["idle", "uptodate", "error"].indexOf(updater.state) >= 0; onClicked: updater.check() }
            Button { text: qsTr("Install"); highlighted: true; visible: updater.state === "available" && updater.canInstall; onClicked: updater.install() }
            Button { text: qsTr("Restart"); highlighted: true; visible: updater.state === "installed"; onClicked: win.restartUpdated() }
        }
        CheckBox {
            text: qsTr("Install updates automatically")
            checked: updater.automatic
            onToggled: updater.automatic = checked
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            opacity: 0.6
            font.pixelSize: 11
            textFormat: Text.StyledText
            onLinkActivated: link => Qt.openUrlExternally(link)
            text: qsTr("MIT licensed. Anime themes © Crystal Dew World and their illustrators, downloaded from CrystalDiskInfo's official page.")
                  + ' <a href="https://github.com/kupecjan1980-pixel/linuxdiskinfo">GitHub</a> · <a href="https://crystalmark.info/">Crystal Dew World</a>'
        }
    }
}
