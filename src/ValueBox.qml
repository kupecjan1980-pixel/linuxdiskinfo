import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A value in a framed box, as CrystalDiskInfo shows its details.
Rectangle {
    property string text

    property bool numeric: false
    // Extra explanation shown on hover (and marked with ⓘ).
    property string tip: ""
    // A web address opened on click (the database suggestion).
    property string link: ""

    // Counters sit in a narrow column; names, modes and mount points take
    // the rest of the width.
    readonly property bool narrow: numeric && Layout.columnSpan === 1
    Layout.fillWidth: !narrow
    Layout.preferredWidth: narrow ? 112 : 160
    Layout.maximumWidth: narrow ? 112 : Number.POSITIVE_INFINITY
    Layout.preferredHeight: 24
    color: win.c.listBg1
    opacity: win.anime ? 0.92 : 1
    border.color: win.c.listLine1
    radius: Math.min(3, theme.radius)

    Label {
        id: value
        text: parent.tip !== "" ? parent.text + "  ⓘ" : parent.text
        anchors.fill: parent
        anchors.leftMargin: 6
        anchors.rightMargin: 6
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: parent.numeric ? Text.AlignRight : Text.AlignLeft
        elide: Text.ElideRight
        color: parent.link !== "" ? theme.accent : win.c.listText1
        font.underline: parent.link !== "" && hover.hovered
        font.pixelSize: 13
        ToolTip.visible: (truncated || parent.tip !== "") && hover.hovered
        ToolTip.text: parent.tip !== "" ? (truncated ? text + "\n\n" : "") + parent.tip : text
        ToolTip.delay: 300
        HoverHandler { id: hover; cursorShape: parent.parent.link !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
        TapHandler { enabled: parent.parent.link !== ""; onTapped: Qt.openUrlExternally(parent.parent.link) }
    }
}
