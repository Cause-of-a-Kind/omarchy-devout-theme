import QtQuick
import Quickshell
import qs.Commons as Commons
import qs.Ui as Ui

Item {
    id: root
    property string moduleName: "coak.devout"
    property var bar: null
    property var settings: ({})
    property bool interactive: true
    property bool pressable: true
    property bool concealed: false
    implicitWidth: button.implicitWidth
    implicitHeight: button.implicitHeight
    function launch() {
        Quickshell.execDetached([Quickshell.env("HOME") + "/.local/bin/devout-open"])
    }
    Ui.WidgetButton {
        id: button
        anchors.fill: parent
        bar: root.bar
        // A geometric cross avoids platform emoji/font substitutions.
        text: ""
        hasVisualContent: true
        fixedWidth: 28
        Item {
            anchors.centerIn: parent
            width: 12
            height: 16
            Rectangle { x: 5; y: 0; width: 2; height: 16; color: button.foreground }
            Rectangle { x: 1; y: 5; width: 10; height: 2; color: button.foreground }
        }
        // Devout's gold accent, and the current theme's accent elsewhere.
        foreground: Commons.Color.accent
        tooltipText: "Devout wallpaper & words"
        horizontalMargin: 7.25
        verticalPadding: 8.75
        onPressed: function(buttonCode) { root.launch() }
    }
}