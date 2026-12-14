import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: root
    visible: true
    width: 1220; height: 900
    minimumWidth: 760; minimumHeight: 580
    title: "Devout · Wallpaper & words"
    color: "#0c1424"
    palette.window: "#0c1424"
    palette.windowText: "#f0e8d8"
    palette.base: "#131f33"
    palette.alternateBase: "#19283e"
    palette.text: "#f0e8d8"
    palette.button: "#29364c"
    palette.buttonText: "#f0e8d8"
    palette.highlight: "#35415a"
    palette.highlightedText: "#d9bc7f"
    palette.placeholderText: "#a2afc2"
    palette.light: "#35415a"
    palette.mid: "#29364c"
    palette.dark: "#0c1424"
    palette.disabled.buttonText: "#f0e8d8"
    palette.disabled.text: "#b8c4d6"
    font.family: "Sans Serif"
    font.pixelSize: 14
    property bool approvedClose: false
    onClosing: function(close) { if (!approvedClose) { close.accepted = false; devout.requestClose() } }
    Connections {
        target: devout
        function onCloseAccepted() { root.approvedClose = true; Qt.callLater(function() { root.close() }) }
        function onChanged() { if (devout.confirmation.length > 0 && !confirm.opened) confirm.open(); else if (devout.confirmation.length === 0 && confirm.opened) confirm.close() }
    }
    component Heading: Label { color: "#d9bc7f"; font.pixelSize: 12; font.letterSpacing: 1.2; textFormat: Text.PlainText }
    component Action: Button {
        id: action
        implicitHeight: 42
        contentItem: Text { text: action.text; color: "#f0e8d8"; font: action.font; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; textFormat: Text.PlainText }
        background: Rectangle { color: action.down ? "#35415a" : "#29364c"; border.color: action.activeFocus ? "#d9bc7f" : "#35415a"; radius: 3 }
    }
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 24; spacing: 16
        Label { text: "DEVOUT"; font.family: "Cinzel Decorative"; font.pixelSize: 28; color: "#d9bc7f"; textFormat: Text.PlainText }
        Label { text: "A scene for stillness. Words to carry with you."; color: "#a2afc2"; textFormat: Text.PlainText }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 24
            ColumnLayout {
                Layout.preferredWidth: root.width < 950 ? 225 : 280
                Layout.fillHeight: true; spacing: 10
                Heading { text: "01  /  SCENE" }
                Repeater {
                    model: devout.scenes
                    delegate: Action {
                        id: sceneButton
                        required property var modelData
                        Layout.fillWidth: true
                        text: (devout.sceneId === modelData.id ? "●  " : "○  ") + (modelData.title || modelData.id)
                        contentItem: RowLayout {
                            spacing: 8
                            Image { source: sceneButton.modelData.thumbnail || ""; Layout.preferredWidth: 52; Layout.preferredHeight: 30; fillMode: Image.PreserveAspectFit; sourceSize.width: 104; sourceSize.height: 60 }
                            Text { text: sceneButton.text; Layout.fillWidth: true; color: devout.sceneId === sceneButton.modelData.id ? "#d9bc7f" : "#f0e8d8"; textFormat: Text.PlainText; wrapMode: Text.WordWrap; font.pixelSize: 12 }
                        }
                        onClicked: devout.chooseScene(modelData.id)
                        Accessible.name: text
                    }
                }
                Heading { text: "02  /  WORDS"; Layout.topMargin: 10 }
                Rectangle {
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 90
                    color: "#131f33"; radius: 3
                    ListView {
                        id: library
                        anchors.fill: parent; anchors.margins: 6; clip: true
                        model: devout.quotes
                        ScrollBar.vertical: ScrollBar {}
                        delegate: ItemDelegate {
                            id: quoteRow
                            required property var modelData
                            width: library.width; height: 58
                            contentItem: Text { text: quoteRow.modelData.reference + (quoteRow.modelData.translation ? " · " + quoteRow.modelData.translation : ""); color: devout.quoteId === quoteRow.modelData.id ? "#d9bc7f" : "#f0e8d8"; wrapMode: Text.WordWrap; textFormat: Text.PlainText; verticalAlignment: Text.AlignVCenter; font.pixelSize: 14 }
                            background: Rectangle { color: devout.quoteId === quoteRow.modelData.id ? "#35415a" : "transparent"; radius: 3 }
                            onClicked: devout.requestQuote(modelData.id)
                        }
                    }
                }
                Action { text: "Add quote"; objectName: "addQuote"; Layout.fillWidth: true; onClicked: devout.requestNew() }
                Action { text: "Remove"; objectName: "removeQuote"; Layout.fillWidth: true; enabled: devout.quoteId !== "none"; onClicked: devout.requestRemove() }
                Label { text: "Only Apply changes the wallpaper.\nPresets can be edited or removed privately."; color: "#a2afc2"; wrapMode: Text.WordWrap; Layout.fillWidth: true; font.pixelSize: 11; textFormat: Text.PlainText }
            }
            ScrollView {
                id: editorScroll
                objectName: "editorScroll"
                Layout.fillWidth: true; Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: editorScroll.availableWidth; spacing: 12
                    Heading { text: "PREVIEW  /  FULL-RESOLUTION COMPOSITION" }
                    Label { objectName: "targetComposition"; text: devout.targetDescription; color: "#a2afc2"; font.pixelSize: 11; textFormat: Text.PlainText; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: Math.max(150,Math.min(340,width*(previewImage.implicitWidth > 0 ? previewImage.implicitHeight/previewImage.implicitWidth : 9/16)))
                        color: "#060b14"
                        Image { id: previewImage; anchors.fill: parent; source: devout.previewUrl; cache: false; fillMode: Image.PreserveAspectFit; asynchronous: false }
                        Label { anchors.centerIn: parent; visible: devout.previewUrl.length === 0; text: devout.busy ? "Rendering preview…" : "Preview unavailable"; color: "#a2afc2"; textFormat: Text.PlainText }
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 25; color: "#c00c1424"; visible: devout.busy
                            Label { anchors.centerIn: parent; text: "Updating — not applicable"; color: "#d9bc7f"; textFormat: Text.PlainText }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Heading { text: devout.quoteId === "none" ? "NEW QUOTE" : "EDIT SAVED QUOTE"; Layout.fillWidth: true }
                        CheckBox { id: dropcap; objectName: "dropcap"; text: "Use drop cap"; checked: devout.dropcap; onToggled: devout.dropcap = checked; palette.windowText: "#f0e8d8" }
                    }
                    TextArea {
                        id: words; objectName: "quoteText"; Layout.fillWidth: true; Layout.preferredHeight: 125
                        text: devout.text; onTextChanged: if (activeFocus) devout.text = text
                        wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText
                        color: "#f0e8d8"; selectionColor: "#35415a"; placeholderText: "Your words…"; padding: 12
                        background: Rectangle { color: "#131f33"; border.color: words.activeFocus ? "#d9bc7f" : "#29364c"; radius: 3 }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        TextField { Layout.fillWidth: true; text: devout.reference; placeholderText: "Reference (optional)"; onTextEdited: devout.reference = text; color: "#f0e8d8" }
                        TextField { Layout.preferredWidth: 110; text: devout.translation; placeholderText: "Version"; onTextEdited: devout.translation = text; color: "#f0e8d8" }
                    }
                    Action { objectName: "saveQuote"; text: devout.quoteId === "none" ? "Save new quote" : "Save changes"; Layout.fillWidth: true; enabled: devout.dirty; onClicked: devout.save() }
                    Label { text: "Reference and version are optional. Version is your label, not an automatic translation."; color: "#a2afc2"; wrapMode: Text.WordWrap; Layout.fillWidth: true; font.pixelSize: 11; textFormat: Text.PlainText }
                    Heading { text: "FOOTER  /  SMALL CLOSING LINE"; Layout.topMargin: 6 }
                    ComboBox {
                        id: footerPreset
                        objectName: "footerPreset"
                        Layout.fillWidth: true; model: devout.footers
                        displayText: "Choose a footer preset…"
                        onActivated: devout.footer = currentText
                        contentItem: Text { text: footerPreset.displayText; color: "#f0e8d8"; textFormat: Text.PlainText; verticalAlignment: Text.AlignVCenter; leftPadding: 12; rightPadding: 30; elide: Text.ElideRight }
                        indicator: Text { x: footerPreset.width-width-12; y: (footerPreset.height-height)/2; text: "▾"; color: "#d9bc7f"; textFormat: Text.PlainText }
                        delegate: ItemDelegate {
                            required property var modelData
                            required property int index
                            width: footerPreset.width
                            contentItem: Text { text: modelData || "No footer · blank"; color: "#f0e8d8"; textFormat: Text.PlainText; wrapMode: Text.WordWrap }
                            background: Rectangle { color: footerPreset.highlightedIndex === index ? "#35415a" : "#131f33" }
                        }
                    }
                    TextField { objectName: "footerText"; Layout.fillWidth: true; text: devout.footer; placeholderText: "Blank for no footer"; onTextEdited: devout.footer = text; color: "#f0e8d8" }
                    Action { text: "Save footer"; Layout.fillWidth: true; enabled: devout.footerDirty; onClicked: devout.saveFooter() }
                    Label { text: "Shown only with a quote. Save your own line, choose a preset, or leave blank."; color: "#a2afc2"; wrapMode: Text.WordWrap; Layout.fillWidth: true; font.pixelSize: 11; textFormat: Text.PlainText }
                    Item { Layout.preferredHeight: 12 }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 16
            Label { text: devout.status; color: "#a2afc2"; wrapMode: Text.WordWrap; Layout.fillWidth: true; textFormat: Text.PlainText }
            Action { objectName: "applyWallpaper"; text: "Apply wallpaper"; enabled: devout.canApply; onClicked: devout.apply()
                background: Rectangle { color: devout.canApply ? "#8d713c" : "#29364c"; radius: 3; border.color: "#d9bc7f" }
            }
        }
    }
    Dialog {
        id: confirm
        anchors.centerIn: parent
        width: Math.min(root.width-60,480)
        modal: true; title: "Confirm"
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: "#131f33"; border.color: "#d9bc7f"; radius: 4 }
        contentItem: ColumnLayout {
            Label { text: devout.confirmation; textFormat: Text.PlainText; wrapMode: Text.WordWrap; Layout.fillWidth: true; color: "#f0e8d8" }
            RowLayout {
                Layout.fillWidth: true
                Action { text: "Keep editing"; Layout.fillWidth: true; onClicked: { confirm.close(); devout.cancelConfirmation() } }
                Action { text: "Discard / continue"; Layout.fillWidth: true; onClicked: { confirm.close(); devout.acceptConfirmation() } }
            }
        }
    }
}
