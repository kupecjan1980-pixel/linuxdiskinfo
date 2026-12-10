import QtQuick
import QtQuick.Controls

// The health and temperature buttons. Anime themes draw them from their own
// glossy PNGs (diskStatusGood, temperatureCaution, …); built-in skins and
// themes without the picture get a plain colored box.
Item {
    id: box
    property string base
    property string status: "unknown"
    property string text
    property string detail
    // Edges of the picture that must not stretch, in logical pixels.
    property int edgeX: 6
    property int edgeY: 6

    readonly property string picture: skins.image(base + win.cap(status), win.sk)
    // The file's scale (…-300.png is three times the logical size). The
    // picture is drawn at that size and scaled down, so it stays sharp and
    // its edges keep their proportions.
    readonly property real k: {
        const m = picture.match(/-(\d+)\.png$/)
        return m ? Number(m[1]) / 100 : 1
    }

    Rectangle {
        anchors.fill: parent
        visible: box.picture === ""
        radius: box.base === "temperature" ? height / 2 : Math.min(6, theme.radius + 2)
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.lighter(win.statusColor(box.status), 1.25) }
            GradientStop { position: 1; color: win.statusColor(box.status) }
        }
    }

    BorderImage {
        visible: box.picture !== ""
        source: box.picture
        width: box.width * box.k
        height: box.height * box.k
        scale: 1 / box.k
        transformOrigin: Item.TopLeft
        border { left: box.edgeX * box.k; right: box.edgeX * box.k; top: box.edgeY * box.k; bottom: box.edgeY * box.k }
        smooth: true
    }

    Column {
        anchors.centerIn: parent
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            text: box.text
            font.pixelSize: box.detail ? 20 : 17
            font.bold: true
            color: box.picture === "" ? "white" : win.c.buttonText
        }
        Label {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: box.detail !== ""
            text: box.detail
            font.pixelSize: 15
            font.bold: true
            color: box.picture === "" ? "white" : win.c.buttonText
        }
    }
}
