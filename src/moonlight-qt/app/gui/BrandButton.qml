import QtQuick
import QtQuick.Controls.Basic

Button {
    id: control
    property string label: ""
    property string iconSource: ""
    property int fontSize: 14
    property bool accent: false
    property bool navigation: false
    property bool selected: false
    property bool quiet: false
    Theme { id: theme }
    implicitHeight: navigation ? 42 : 38
    implicitWidth: label ? row.implicitWidth + (accent ? 36 : 26) : 38
    Accessible.name: label || ToolTip.text || ""
    padding: 0
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        Row {
            id: row
            x: control.navigation && control.label ? 14 : Math.round((parent.width - width) / 2)
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10
            Image {
                visible: !!control.iconSource
                source: control.iconSource
                sourceSize: Qt.size(20,20)
                anchors.verticalCenter: parent.verticalCenter
                opacity: control.enabled ? 1 : 0.5
            }
            Text {
                visible: !!control.label
                text: control.label
                color: !control.enabled ? theme.textTertiary : control.accent ? theme.actionText :
                       control.selected || control.quiet ? theme.primary : theme.text
                font.pixelSize: control.fontSize
                font.family: theme.fontFamily
                font.weight: control.accent || control.selected ? Font.DemiBold : Font.Normal
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
    background: Rectangle {
        radius: theme.radiusControl
        color: !control.enabled ? theme.surfaceAlt :
               control.accent ? (control.down ? "#004caa" : control.hovered ? "#0056bc" : theme.action) :
               control.down ? theme.border : control.selected ? theme.selected :
               control.hovered ? theme.surfaceHover : control.navigation || control.quiet ? "transparent" : theme.surfaceAlt
        border.width: control.visualFocus ? 2 : 0
        border.color: control.accent ? theme.actionText : theme.primary
        Rectangle {
            visible: control.visualFocus
            anchors.fill: parent
            anchors.margins: -3
            radius: parent.radius + 3
            color: "transparent"; border.width: 2; border.color: theme.primary
        }
        Behavior on color { enabled: theme.motion; ColorAnimation { duration: 110 } }
    }
}
