import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1100
    height: 700
    minimumWidth: 820
    minimumHeight: 540
    visible: true
    title: "LinuxDiskInfo Anime Edition"

    // The skin's colors (CrystalDiskInfo theme.ini) and whether it has a
    // character picture; the built-in skins have none.
    readonly property var c: skins.colors
    readonly property bool anime: skins.characterPosition >= 0
    readonly property string sk: skins.current
    readonly property var disk: monitor.disks.length > 0
                                ? monitor.disks[Math.min(monitor.current, monitor.disks.length - 1)] : null
    readonly property int characterWidth: anime ? Math.min(Math.round(Math.max(width, height) * 0.328),
                                                           Math.round(width * 0.42)) : 0
    property bool helpVisible: false
    readonly property var hw: disk && disk.hardware ? disk.hardware : ({})
    readonly property bool hasChip: !!(hw.controller || hw.dram)
    readonly property bool hasMedia: !!(hw.nand || hw.cache)

    color: c.window
    Material.theme: c.dark ? Material.Dark : Material.Light
    Material.accent: theme.accent
    Material.foreground: c.labelText
    Material.roundedScale: theme.radius

    function statusColor(s) {
        return s === "good" ? "#2f80ed" : s === "caution" ? "#e5b400" : s === "bad" ? "#e03c31" : "#8a8a8a"
    }
    function statusText(s) {
        return s === "good" ? qsTr("Good") : s === "caution" ? qsTr("Caution")
             : s === "bad" ? qsTr("Bad") : qsTr("Unknown")
    }
    // "good" -> "Good", as the theme's file names spell it.
    function cap(s) { return s.charAt(0).toUpperCase() + s.slice(1) }
    function temperatureText(t) { return t > 0 ? t + " °C" : "-- °C" }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: Qt.quit() }
    Shortcut { sequences: ["Space", "F5", "R"]; context: Qt.ApplicationShortcut; onActivated: monitor.refresh(true) }
    Shortcut { sequence: "T"; context: Qt.ApplicationShortcut; onActivated: picker.visible ? picker.close() : picker.open() }
    Shortcut { sequence: "]"; context: Qt.ApplicationShortcut; onActivated: skins.next() }
    Shortcut { sequence: "["; context: Qt.ApplicationShortcut; onActivated: skins.previous() }
    Shortcut { sequences: ["Right", "Ctrl+PgDown", "Tab"]; context: Qt.ApplicationShortcut; enabled: !picker.visible; onActivated: monitor.next() }
    Shortcut { sequences: ["Left", "Ctrl+PgUp", "Shift+Tab"]; context: Qt.ApplicationShortcut; enabled: !picker.visible; onActivated: monitor.previous() }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; picker.close() } }
    Repeater {
        model: 9
        Item { Shortcut { sequence: String(index + 1); context: Qt.ApplicationShortcut; onActivated: monitor.current = index } }
    }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // Two layers, so a theme switch decodes the new 3000-pixel picture in
        // the background and fades over the old one instead of flashing.
        Item {
            id: backdrop
            anchors.fill: parent
            property string wanted: skins.background
            property int shown: 0
            onWantedChanged: {
                const back = shown === 0 ? layerB : layerA
                back.position = skins.characterPosition
                back.source = wanted
                if (wanted === "") shown = -1
            }
            Component.onCompleted: { layerA.position = skins.characterPosition; layerA.source = wanted }

            BackdropLayer { id: layerA; visible: backdrop.shown === 0 || opacity > 0; opacity: backdrop.shown === 0 ? 1 : 0
                onReady: if (source == backdrop.wanted) backdrop.shown = 0 }
            BackdropLayer { id: layerB; visible: backdrop.shown === 1 || opacity > 0; opacity: backdrop.shown === 1 ? 1 : 0
                onReady: if (source == backdrop.wanted) backdrop.shown = 1 }
        }

        Image {
            visible: win.anime && source != ""
            source: skins.copyright
            x: skins.characterPosition === 1 ? win.width - win.characterWidth + 8 : 8
            width: win.characterWidth - 16
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 8
            height: width / 13.6
            fillMode: Image.PreserveAspectFit
            sourceSize.width: 1000
            smooth: true
            mipmap: true
        }

        Item {
            id: panel
            x: skins.characterPosition === 0 ? win.characterWidth : 0
            width: win.width - win.characterWidth
            height: win.height

            Rectangle { anchors.fill: parent; color: c.glass; opacity: win.anime ? c.glassAlpha : 1 }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 10
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Label { text: "LinuxDiskInfo"; font.bold: true; font.pixelSize: 15; color: c.labelText }
                    Label { text: "Anime Edition"; font.pixelSize: 15; color: c.labelText; opacity: 0.65 }
                    Item { Layout.fillWidth: true }
                    Label {
                        text: monitor.updated ? qsTr("Updated %1").arg(monitor.updated) : ""
                        color: c.labelText; opacity: 0.6; font.pixelSize: 11
                    }
                    ToolButton { text: qsTr("Refresh"); onClicked: monitor.refresh(true); ToolTip.visible: hovered; ToolTip.text: "F5" }
                    ToolButton { text: qsTr("Themes"); onClicked: picker.open(); ToolTip.visible: hovered; ToolTip.text: "T, [ ]" }
                    ToolButton { text: "ⓘ"; onClicked: { aboutDialog.showUpdateNotes = false; aboutDialog.open() } ToolTip.visible: hovered; ToolTip.text: qsTr("About and updates") }
                    ToolButton { text: "?"; onClicked: win.helpVisible = !win.helpVisible }
                }

                // One button per drive, as CrystalDiskInfo has above the details.
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    ListView {
                        id: tabs
                        Layout.fillWidth: true
                        Layout.preferredHeight: 48
                        orientation: ListView.Horizontal
                        spacing: 2
                        clip: true
                        interactive: contentWidth > width
                        model: monitor.disks
                        currentIndex: monitor.current
                        readonly property bool mini: monitor.disks.length * 86 > width
                        delegate: DiskTab {
                            required property var modelData
                            required property int index
                            info: modelData
                            selected: index === monitor.current
                            mini: tabs.mini
                            onClicked: monitor.current = index
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: win.disk ? win.disk.model + "  " + win.disk.size : monitor.error
                    font.pixelSize: win.disk ? 22 : 14
                    font.bold: !!win.disk
                    color: c.labelText
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    wrapMode: win.disk ? Text.NoWrap : Text.WordWrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    visible: !!win.disk

                    ColumnLayout {
                        Layout.preferredWidth: 160
                        Layout.alignment: Qt.AlignTop
                        spacing: 4
                        Label { text: qsTr("Health Status"); color: c.labelText; Layout.alignment: Qt.AlignHCenter }
                        StatusBox {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 60
                            base: "diskStatus"
                            status: win.disk ? win.disk.health : "unknown"
                            text: win.statusText(status)
                            detail: win.disk && win.disk.life >= 0 ? win.disk.life + " %" : ""
                            edgeX: 6; edgeY: 6
                        }
                        Item { Layout.preferredHeight: 4 }
                        Label { text: qsTr("Temperature"); color: c.labelText; Layout.alignment: Qt.AlignHCenter }
                        StatusBox {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 110
                            Layout.preferredHeight: 32
                            base: "temperature"
                            status: win.disk ? win.disk.temperatureStatus : "unknown"
                            text: win.temperatureText(win.disk ? win.disk.temperature : 0)
                            edgeX: 14; edgeY: 4
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        columns: 4
                        rowSpacing: 3
                        columnSpacing: 6
                        FieldLabel { text: qsTr("Firmware") }
                        ValueBox { text: win.disk ? win.disk.firmware : "" }
                        FieldLabel { text: qsTr("Total Host Reads") }
                        ValueBox { text: win.disk ? win.disk.hostReads : ""; numeric: true }
                        FieldLabel { text: qsTr("Serial Number") }
                        ValueBox { text: win.disk ? win.disk.serial : "" }
                        FieldLabel { text: qsTr("Total Host Writes") }
                        ValueBox { text: win.disk ? win.disk.hostWrites : ""; numeric: true }
                        FieldLabel { text: qsTr("Interface") }
                        ValueBox { text: win.disk ? win.disk.interface : "" }
                        FieldLabel { text: qsTr("Rotation Rate") }
                        ValueBox { text: win.disk ? win.disk.rotation : ""; numeric: true }
                        FieldLabel { text: qsTr("Transfer Mode") }
                        ValueBox { text: win.disk ? win.disk.transfer : "" }
                        FieldLabel { text: qsTr("Power On Count") }
                        ValueBox { text: win.disk ? win.disk.powerOnCount : ""; numeric: true }
                        FieldLabel { text: qsTr("Mounted At") }
                        ValueBox { text: win.disk ? win.disk.mountText : "" }
                        FieldLabel { text: qsTr("Power On Hours") }
                        ValueBox { text: win.disk ? win.disk.powerOnHours : ""; numeric: true }
                        FieldLabel { text: qsTr("Standard") }
                        ValueBox { text: win.disk ? win.disk.standard : ""; Layout.columnSpan: 3 }
                        FieldLabel { text: qsTr("Features") }
                        ValueBox { text: win.disk ? win.disk.features : ""; Layout.columnSpan: 3 }

                        // What the drive is built from; rows without anything
                        // known are left out.
                        FieldLabel { text: qsTr("Product"); visible: !!win.hw.product }
                        ValueBox { text: win.hw.product || ""; tip: win.hw.notes || ""; Layout.columnSpan: 3; visible: !!win.hw.product }
                        FieldLabel { text: qsTr("Controller"); visible: win.hasChip }
                        ValueBox { text: win.hw.controller || "----"; visible: win.hasChip }
                        FieldLabel { text: qsTr("DRAM"); visible: win.hasChip }
                        ValueBox { text: win.hw.dram || "----"; numeric: true; visible: win.hasChip }
                        FieldLabel { text: qsTr("NAND"); visible: win.hasMedia }
                        ValueBox { text: win.hw.nand || "----"; visible: win.hasMedia }
                        FieldLabel { text: qsTr("Cache"); visible: win.hasMedia }
                        ValueBox { text: win.hw.cache || "----"; numeric: true; visible: win.hasMedia }
                    }
                }

                AttributeList {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    rows: win.disk ? win.disk.attributes : []
                    nvme: win.disk ? win.disk.kind === "nvme" : false
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: skins.busy
                    Label { text: skins.jobText; color: c.labelText; Layout.fillWidth: true; elide: Text.ElideRight }
                    ProgressBar { Layout.preferredWidth: 160; value: skins.progress; indeterminate: skins.progress < 0 }
                    ToolButton { text: qsTr("Cancel"); onClicked: skins.cancel() }
                }
            }
        }

        // A first start has no anime themes yet: say where they come from.
        Rectangle {
            visible: skins.skins.length <= 2 && !picker.visible
            anchors.horizontalCenter: panel.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            width: Math.min(panel.width - 40, welcome.implicitWidth + 32)
            height: welcome.implicitHeight + 20
            radius: theme.radius
            color: theme.accent
            RowLayout {
                id: welcome
                anchors.centerIn: parent
                spacing: 12
                Label {
                    text: qsTr("No anime themes yet. Get Shizuku, Kurei Kei and Aoi from CrystalDiskInfo's official page.")
                    color: theme.accentForeground
                    wrapMode: Text.WordWrap
                    Layout.maximumWidth: panel.width - 200
                }
                Button { text: qsTr("Get themes"); onClicked: picker.open() }
            }
        }

        // A new version: say so, with its notes one click away.
        Rectangle {
            visible: ["available", "downloading", "installed"].indexOf(updater.state) >= 0
                     && !picker.visible && !aboutDialog.visible && !updateDismissed
            property bool updateDismissed: false
            id: updateBanner
            anchors.horizontalCenter: panel.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            width: Math.min(panel.width - 40, updateRow.implicitWidth + 32)
            height: updateRow.implicitHeight + 20
            radius: theme.radius
            color: theme.accent
            z: 5
            RowLayout {
                id: updateRow
                anchors.centerIn: parent
                spacing: 10
                Label {
                    color: theme.accentForeground
                    text: updater.state === "installed" ? qsTr("Version %1 is installed.").arg(updater.latest)
                        : updater.state === "downloading" ? qsTr("Downloading version %1…").arg(updater.latest)
                        : qsTr("Version %1 is available.").arg(updater.latest)
                }
                Button { text: qsTr("What's new"); onClicked: { aboutDialog.showUpdateNotes = true; aboutDialog.open() } }
                Button { text: qsTr("Restart"); visible: updater.state === "installed"; highlighted: true; onClicked: updater.restart() }
                Button { text: qsTr("Install"); visible: updater.state === "available" && updater.canInstall; onClicked: updater.install() }
                ToolButton { text: "✕"; onClicked: updateBanner.updateDismissed = true }
            }
        }

        Rectangle {
            id: toast
            property alias text: toastLabel.text
            visible: opacity > 0
            opacity: toastTimer.running ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 200 } }
            anchors.horizontalCenter: panel.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 52
            width: toastLabel.implicitWidth + 28
            height: toastLabel.implicitHeight + 16
            radius: theme.radius
            color: "#e0101014"
            z: 10
            Label { id: toastLabel; anchors.centerIn: parent; color: "white" }
            Timer { id: toastTimer; interval: 3500 }
            Connections {
                target: skins
                function onMessage(text) { toast.text = text; toastTimer.restart() }
            }
        }

        DropArea {
            anchors.fill: parent
            onDropped: drop => {
                for (const url of drop.urls) skins.importPath(url.toString())
                drop.accept()
            }
        }

        HelpOverlay { anchors.fill: parent; visible: win.helpVisible; onClose: win.helpVisible = false }
    }

    ThemePicker { id: picker }
    AboutDialog { id: aboutDialog }
    Component.onCompleted: {
        if (startWithThemes) picker.open()
        if (startWithAbout) aboutDialog.open()
    }
}
