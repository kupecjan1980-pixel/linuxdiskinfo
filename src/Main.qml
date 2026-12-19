import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1100
    height: 780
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
    readonly property bool isSsd: !!disk && disk.rotation.indexOf("SSD") >= 0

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
                    Label { text: appVersion; font.pixelSize: 15; color: c.labelText; opacity: 0.65 }
                    Item { Layout.fillWidth: true }
                    Label {
                        text: monitor.updated ? qsTr("Updated %1").arg(monitor.updated) : ""
                        color: c.labelText; opacity: 0.6; font.pixelSize: 11
                    }
                    ToolButton { text: qsTr("Refresh"); onClicked: monitor.refresh(true); ToolTip.visible: hovered; ToolTip.text: "F5" }
                    ToolButton { text: qsTr("Themes"); onClicked: picker.open(); ToolTip.visible: hovered; ToolTip.text: "T, [ ]" }
                    ToolButton {
                        // 19 Dec 2026: English by default, Czech as a choice; names in their own language so either can be found
                        text: qsTr("Language")
                        onClicked: languageMenu.popup(this, 0, height)
                        Menu {
                            id: languageMenu
                            MenuItem { text: "English"; checkable: true; checked: translator.language === "en"; onTriggered: translator.setLanguage("en") }
                            MenuItem { text: "Čeština"; checkable: true; checked: translator.language === "cs"; onTriggered: translator.setLanguage("cs") }
                        }
                    }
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
                    text: win.disk ? win.disk.model + "  " + win.disk.size + (win.disk.usbSpeed ? "  ·  USB " + win.disk.usbSpeed : "") : monitor.error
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
                        FieldLabel { text: qsTr("Link"); visible: !!(win.disk && win.disk.link) }
                        ValueBox {
                            text: win.disk && win.disk.link ? win.disk.link : ""
                            Layout.columnSpan: 3
                            visible: !!(win.disk && win.disk.link)
                            tip: qsTr("Lanes and speed the link runs at now, read from the kernel, and the bandwidth they give.")
                        }
                        FieldLabel { text: qsTr("Supported"); visible: !!(win.disk && win.disk.linkSupported) }
                        ValueBox {
                            text: win.disk && win.disk.linkSupported ? win.disk.linkSupported : ""
                            Layout.columnSpan: 3
                            visible: !!(win.disk && win.disk.linkSupported)
                            tip: qsTr("The most the drive's controller and the M.2 port can do. The port's maximum is what the processor or chipset side offers; the slot itself may be wired for fewer lanes.")
                        }
                        FieldLabel { text: qsTr("Product") }
                        ValueBox {
                            Layout.columnSpan: 3
                            text: win.hw.product || qsTr("Not in the drive database yet — click to suggest it")
                            tip: win.hw.known ? (win.hw.notes || "")
                               : qsTr("This model is not in the drive database yet, so only what the drive reports itself is shown. Click to open a suggestion on GitHub with its model, firmware and capacity (no serial number).")
                            link: win.hw.known || win.hw.controller || !win.isSsd ? "" : (win.hw.suggestUrl || "")
                        }
                        FieldLabel { text: qsTr("Controller"); visible: win.isSsd }
                        ValueBox { text: win.hw.controller || qsTr("Not published"); Layout.columnSpan: 3; visible: win.isSsd }
                        FieldLabel { text: qsTr("Chip"); visible: win.isSsd && !!win.hw.chip }
                        ValueBox {
                            text: win.hw.chip || ""; Layout.columnSpan: 3; visible: win.isSsd && !!win.hw.chip
                            tip: qsTr("The controller's processor cores and clock, who made the chip and at what process, and how many NAND channels it drives in parallel. From the TechPowerUp SSD database.")
                        }
                        FieldLabel { text: qsTr("DRAM"); visible: win.isSsd }
                        ValueBox { text: win.hw.dram || qsTr("Not published"); Layout.columnSpan: 3; visible: win.isSsd }
                        FieldLabel { text: qsTr("NAND"); visible: win.isSsd }
                        ValueBox { text: win.hw.nand || qsTr("Not published"); Layout.columnSpan: 3; visible: win.isSsd }
                        FieldLabel { text: qsTr("Cache"); visible: !win.isSsd && !!win.hw.cache }
                        ValueBox { text: win.hw.cache || ""; Layout.columnSpan: 3; visible: !win.isSsd && !!win.hw.cache }
                    }
                }

                // An NVMe drive in a USB enclosure whose bridge needs root to
                // pass S.M.A.R.T. through: offer to ask for it.
                Rectangle {
                    Layout.fillWidth: true
                    visible: !!(win.disk && win.disk.bridgeNeedsAccess)
                    implicitHeight: bridgeRow.implicitHeight + 16
                    radius: theme.radius
                    color: theme.accent
                    RowLayout {
                        id: bridgeRow
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 10
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: theme.accentForeground
                            text: monitor.bridgeError ? monitor.bridgeError
                                : qsTr("This NVMe drive sits behind a %1 USB bridge. Reading its S.M.A.R.T. data needs administrator rights: enter your password once, and from then on it is read by itself, like an internal drive.").arg(win.disk ? win.disk.bridge : "")
                        }
                        Button {
                            text: monitor.bridgeBusy ? qsTr("Reading…") : qsTr("Read S.M.A.R.T.")
                            enabled: !monitor.bridgeBusy
                            onClicked: monitor.readBridges()
                        }
                    }
                }

                AttributeList {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    rows: win.disk ? win.disk.attributes : []
                    nvme: win.disk ? win.disk.kind === "nvme" : false
                    flash: win.disk ? win.disk.kind === "flash" : false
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
                Button { text: qsTr("Restart"); visible: updater.state === "installed"; highlighted: true; onClicked: win.restartUpdated() }
                Button { text: qsTr("Install"); visible: updater.state === "available" && updater.canInstall; onClicked: updater.install() }
                ToolButton { text: "✕"; onClicked: updateBanner.updateDismissed = true }
            }
        }

        // After an update restart: what changed, one click away.
        Rectangle {
            id: justUpdatedBanner
            property bool shown: false
            visible: shown && !aboutDialog.visible
            anchors.horizontalCenter: panel.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            width: justRow.implicitWidth + 32
            height: justRow.implicitHeight + 20
            radius: theme.radius
            color: theme.accent
            z: 6
            RowLayout {
                id: justRow
                anchors.centerIn: parent
                spacing: 10
                Label { id: justUpdated; color: theme.accentForeground }
                Button { text: qsTr("What's new"); onClicked: { aboutDialog.showUpdateNotes = false; aboutDialog.open(); justUpdatedBanner.shown = false } }
                ToolButton { text: "✕"; onClicked: justUpdatedBanner.shown = false }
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
    // Comes back on the same drive after an update restarts the app.
    function restartUpdated() { updater.restart(["--disk", String(monitor.current + 1)]) }

    // Like the other apps: a freshly installed update restarts the window by
    // itself, unless a theme download is running (then right after it).
    Timer {
        id: autoRestart
        interval: 4000
        onTriggered: skins.busy ? restart() : win.restartUpdated()
    }
    Connections {
        target: updater
        function onChanged() {
            if (updater.state === "installed" && updater.automatic && !autoRestart.running) {
                toast.text = qsTr("Updated to %1, restarting…").arg(updater.latest)
                toastTimer.restart()
                autoRestart.start()
            }
        }
    }

    Component.onCompleted: {
        const from = updater.takeUpdatedFrom()
        if (from !== "") {
            justUpdated.text = qsTr("Updated from %1 to %2.").arg(from).arg(updater.current)
            justUpdatedBanner.shown = true
        }
        if (startWithThemes) picker.open()
        if (startWithAbout) aboutDialog.open()
    }
}
