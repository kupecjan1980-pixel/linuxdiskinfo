import QtQuick
import QtQuick.Controls

// One drive above the details: its status, temperature and where it is
// mounted. Anime themes draw it from their four-state button sprite
// (normal, hover, pressed, selected).
Item {
    id: tab
    property var info
    property bool selected: false
    property bool mini: false
    signal clicked()

    width: mini ? 42 : 84
    height: 48

    readonly property string picture: skins.image("disk" + win.cap(info.health) + (mini ? "Mini" : ""), win.sk)
    readonly property int frame: selected ? 3 : mouse.pressed ? 2 : mouse.containsMouse ? 1 : 0

    Item {
        anchors.fill: parent
        clip: true
        visible: tab.picture !== ""
        Image {
            source: tab.picture
            width: tab.width
            height: tab.height * 4
            y: -tab.frame * tab.height
            smooth: true
            mipmap: true
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: tab.picture === ""
        color: tab.selected ? win.c.listBg1 : mouse.containsMouse ? win.c.listBg2 : "transparent"
        border.color: win.c.listLine1
        radius: Math.min(4, theme.radius)
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 2
            visible: tab.selected
            color: theme.accent
        }
        Rectangle {
            x: 4; y: 4
            width: 12; height: 12; radius: 6
            color: win.statusColor(tab.info.health)
        }
    }

    Column {
        x: tab.mini ? 3 : 20
        y: tab.mini ? 15 : 3
        width: tab.width - x - 2
        Label {
            visible: !tab.mini
            width: parent.width
            text: win.statusText(tab.info.health)
            font.pixelSize: 11
            font.bold: true
            color: win.c.labelText
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            text: win.temperatureText(tab.info.temperature)
            font.pixelSize: 11
            color: win.c.labelText
            elide: Text.ElideRight
        }
        Label {
            width: parent.width
            text: tab.info.shortMount
            font.pixelSize: 11
            color: win.c.labelText
            elide: Text.ElideMiddle
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        onClicked: tab.clicked()
    }
    ToolTip.visible: mouse.containsMouse
    ToolTip.delay: 600
    ToolTip.text: info.model + "\n" + info.device + (info.usbSpeed ? "\nUSB " + info.usbSpeed : "")
}
