import QtQuick

// One layer of the theme's background picture: a square as large as the
// window's longer side, pinned to the side the character stands on.
Image {
    id: layer
    property int position: 0
    signal ready()

    readonly property real side: Math.max(parent.width, parent.height)
    width: side
    height: side
    x: position === 1 ? parent.width - side : 0
    asynchronous: true
    // A fixed decode size, so resizing the window never reloads the file.
    sourceSize: Qt.size(2048, 2048)
    fillMode: Image.Stretch
    smooth: true
    mipmap: true
    Behavior on opacity { NumberAnimation { duration: 220 } }
    onStatusChanged: if (status === Image.Ready) layer.ready()
}
