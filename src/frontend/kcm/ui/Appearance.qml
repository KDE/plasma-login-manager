/*
SPDX-FileCopyrightText: 2020 David Redondo <kde@david-redondo.de>
SPDX-FileCopyrightText: 2025 Oliver Beard <olib141@outlook.com>

SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

import org.kde.kcmutils as KCM
import org.kde.kirigami as Kirigami

Kirigami.ScrollablePage {
    // The following two must be set for correct alignment with wallpaper config
    id: appearanceRoot
    property alias parentLayout: parentLayout
    // Plugins expect these two properties
    property var wallpaper: kcm.wallpaperIntegration
    property var configDialog: kcm

    title: i18nc("@title:window page title", "Appearance")

    padding: 6  // Layout_ChildMarginWidth from Breeze

    Kirigami.FormAlignmentGroup { id: plmFormAlignmentGroup  }

    actions: [
        Kirigami.Action {
            displayComponent: RowLayout {
                spacing: 0
                QQC2.Label {
                    id: typelabel
                    Kirigami.MnemonicData.enabled: true
                    Kirigami.MnemonicData.label: i18nc("@label:listbox Wallpaper plugin type, keep short", "Wallpaper type:")
                    Kirigami.MnemonicData.controlType: Kirigami.MnemonicData.ActionElement
                    text: Kirigami.MnemonicData.richTextLabel
                }

                QQC2.ComboBox {
                id: wallpaperComboBox
                    model: kcm.availableWallpaperPlugins()
                    textRole: "name"
                    valueRole: "id"
                    currentIndex: model.findIndex(wallpaper => wallpaper["id"] === kcm.settings.wallpaperPluginId)
                    displayText: currentText
                    flat: !wallpaperTypeHighlighter.nonDefaultHighlightVisible
                    // HACK: desktop-style does not give us implicitIndicatorWidth, so guess a gridUnit
                    // drop once we no longer care about desktop-style compatibility
                    implicitWidth: comboBoxTextMetrics.advanceWidth + Math.round (Math.max(implicitIndicatorWidth, Kirigami.Units.gridUnit * 1.5)) + spacing + leftPadding + rightPadding

                    onActivated: index => {
                        kcm.settings.wallpaperPluginId = model[index]["id"]
                    }

                    Shortcut {
                        sequence: typelabel.Kirigami.MnemonicData.sequence
                        onActivated: wallpaperComboBox.forceActiveFocus(Qt.ShortcutFocusReason)
                    }

                    TextMetrics {
                        id: comboBoxTextMetrics
                        text: wallpaperComboBox.displayText
                    }

                    KCM.SettingStateBinding {
                        id: wallpaperTypeHighlighter
                        configObject: kcm.settings
                        settingName: "wallpaperPluginId"
                    }
                }

                TapHandler {
                    onPressedChanged: if (pressed) {
                        if (wallpaperComboBox.popup.opened) {
                            wallpaperComboBox.popup.close()
                        } else {
                            wallpaperComboBox.popup.open()
                        }
                    }
                }
            }
        }
    ]

    ColumnLayout {
        anchors.fill: parent
        spacing: Kirigami.Units.smallSpacing

        Kirigami.Form {
            Layout.fillWidth: true
            Kirigami.FormAlignmentGroup.group: plmFormAlignmentGroup
            Kirigami.FormGroup {
                Kirigami.FormEntry {
                    title: i18nc("@option:check prefix, completes … Show clock", "Clock:")
                    contentItem: QQC2.CheckBox {
                        text: i18nc("@option:check, completes Clock:", "Show clock")

                        checked: kcm.settings.showClock
                        onToggled: kcm.settings.showClock = checked

                        KCM.SettingStateBinding {
                            configObject: kcm.settings
                            settingName: "ShowClock"
                        }
                    }
                }
            }
        }

        Kirigami.FormLayout { // kept for backward compatibility
            id: parentLayout // Don't change needed for correct alignment with wallpaper config
        }

        WallpaperConfig {
            id: wallpaperConfig
            sourceFile: kcm.wallpaperConfigFile
            onConfigurationChanged: kcm.updateState()
            onConfigurationForceChanged: kcm.forceUpdateState()
            // Cancel out page margins so it touches the edges
            Layout.margins: -appearanceRoot.padding
            Binding {
                target: wallpaperConfig.currentItem
                when: wallpaperConfig.currentItem.hasOwnProperty("formAlignmentGroup")
                property: "formAlignmentGroup"
                value: plmFormAlignmentGroup
            }
        }
    }
}
