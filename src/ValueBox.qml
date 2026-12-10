import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A value in a framed box, as CrystalDiskInfo shows its details.
Rectangle {
    property alias text: value.text
    property bool numeric: false

    // Names and modes get more room than the counters beside them.
    Layout.horizontalStretchFactor: numeric ? 2 : 3

    Layout.fillWidth: true
    Layout.preferredHeight: 24
    Layout.minimumWidth: 90
    color: win.c.listBg1
    opacity: win.anime ? 0.92 : 1
    border.color: win.c.listLine1
    radius: Math.min(3, theme.radius)

    Label {
        id: value
        anchors.fill: parent
        anchors.leftMargin: 6
        anchors.rightMargin: 6
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: parent.numeric ? Text.AlignRight : Text.AlignLeft
        elide: Text.ElideRight
        color: win.c.listText1
        font.pixelSize: 13
        ToolTip.visible: truncated && hover.hovered
        ToolTip.text: text
        HoverHandler { id: hover }
    }
}
