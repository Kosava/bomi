// SPDX-License-Identifier: GPL-2.0-or-later
// Qt 6 adaptation of the Simple, Modern and GaN control panels.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: panel
    required property var controller
    property color accent: "#82c9ff"
    property string theme: "simple"
    property bool playing: false
    property bool muted: false
    property real progress: 0
    property real loudness: 0
    property string times: ""
    property string caption: ""
    readonly property bool simple: theme === "simple"
    readonly property bool modern: theme === "modern"
    readonly property bool gan: theme === "GaN"
    readonly property color ink: simple ? "#141414" : "white"
    color: simple ? "#c1c1c1" : gan ? "#242932" : "#101215"

    component KeyButton: Item {
        id: key
        required property string icon
        required property string cmd
        property real amount: 0
        property int size: 26
        implicitWidth: size
        implicitHeight: size
        Layout.alignment: Qt.AlignVCenter
        Image {
            anchors.fill: parent
            anchors.margins: mouse.pressed ? 3 : 1
            source: "qrc:/" + panel.theme + "/" + key.icon + ".png"
            fillMode: Image.PreserveAspectFit
            opacity: mouse.containsMouse ? 1 : 0.85
        }
        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: panel.controller.request(key.cmd, key.amount)
        }
    }
    component Scrubber: Item {
        id: slider
        property bool volume: false
        readonly property real fraction: drag.pressed ? Math.max(0, Math.min(1, drag.mouseX / width))
                                                     : volume ? panel.loudness : panel.progress
        implicitHeight: 20
        Layout.alignment: Qt.AlignVCenter
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: panel.simple ? 12 : 5
            radius: panel.simple ? 0 : 2
            color: panel.simple ? "#898989" : "#5b626a"
            Rectangle {
                height: parent.height
                width: parent.width * slider.fraction
                color: panel.simple ? "#eeeeee" : panel.accent
                radius: parent.radius
            }
            Rectangle {
                visible: !panel.simple
                width: 10; height: 10; radius: 5
                anchors.verticalCenter: parent.verticalCenter
                x: (parent.width - width) * slider.fraction
                color: "#ffffff"
            }
        }
        MouseArea {
            id: drag
            hoverEnabled: !slider.volume
            onPositionChanged: mouse => {
                if (!slider.volume) panel.controller.request("hover", Math.max(0, Math.min(1,mouse.x/width)))
            }
            onExited: if (!slider.volume) panel.controller.request("hover", -1)
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onReleased: mouse => panel.controller.request(slider.volume ? "volume" : "position",
                                                           Math.max(0, Math.min(1,mouse.x / width)))
        }
    }
    component ClockLabel: Text {
        text: panel.times
        color: panel.ink
        font.pixelSize: 13
        Layout.alignment: Qt.AlignVCenter
    }
    Loader {
        anchors.centerIn: parent
        width: panel.modern ? Math.min(540, parent.width) : parent.width
        height: parent.height
        sourceComponent: panel.simple ? compact : expanded
    }
    Component {
        id: compact
        RowLayout {
            spacing: 7
            KeyButton { icon: panel.playing ? "pause" : "play"; cmd: "toggle"; objectName: "toggle"; Layout.leftMargin: 6 }
            Scrubber { Layout.fillWidth: true }
            ClockLabel {}
            Scrubber { volume: true; Layout.preferredWidth: 100; Layout.rightMargin: 10 }
        }
    }
    Component {
        id: expanded
        Item {
            Loader {
                anchors.fill: parent
                active: panel.modern
                sourceComponent: Image { source: "qrc:/modern/bg.png" }
            }
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: panel.modern ? 15 : 6
                spacing: 0
                RowLayout {
                    Text {
                        text: panel.caption; textFormat: Text.PlainText
                        color: panel.ink; font.pixelSize: 13
                        Layout.fillWidth: true
                        elide: Text.ElideMiddle
                    }
                    ClockLabel {}
                }
                Scrubber { Layout.fillWidth: true }
                RowLayout {
                    spacing: 5
                    KeyButton {
                        icon: panel.modern ? (panel.muted ? "volume-checked" : "volume")
                                           : (panel.muted ? "mute-checked" : "mute")
                        cmd: "mute"; size: 21
                    }
                    Scrubber { volume: true; Layout.preferredWidth: 82 }
                    Item { Layout.fillWidth: true }
                    Loader {
                        active: panel.gan
                        sourceComponent: KeyButton { icon: "prev"; cmd: "prev" }
                    }
                    KeyButton { icon: panel.modern ? "seek-backward" : "backward"; cmd: "seek"; amount: panel.modern ? -30 : -5 }
                    KeyButton { icon: panel.playing ? "pause" : "play"; cmd: "toggle"; size: 32; objectName: "toggle" }
                    KeyButton { icon: panel.modern ? "seek-forward" : "forward"; cmd: "seek"; amount: panel.modern ? 30 : 5 }
                    Loader {
                        active: panel.gan
                        sourceComponent: KeyButton { icon: "next"; cmd: "next" }
                    }
                    Item { Layout.fillWidth: true }
                    Loader {
                        active: panel.gan
                        sourceComponent: Row {
                            KeyButton { icon: "audios"; cmd: "audio" }
                            KeyButton { icon: "subs"; cmd: "sub" }
                            KeyButton { icon: "playlist"; cmd: "list" }
                        }
                    }
                    Item { visible: panel.modern; Layout.preferredWidth: 100 }
                }
            }
        }
    }
}
