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
            displayComponent: QQC2.ComboBox {
                id: wallpaperComboBox
                Kirigami.FormData.label: i18n("Wallpaper type:")
                model: kcm.availableWallpaperPlugins()
                textRole: "name"
                valueRole: "id"
                currentIndex: model.findIndex(wallpaper => wallpaper["id"] === kcm.settings.wallpaperPluginId)
                displayText: i18nc("@label:listbox Wallpaper plugin type, %1 is plugin name, keep short", "Wallpaper Type: %1", currentText)
                flat: !wallpaperTypeHighlighter.nonDefaultHighlightVisible
                // HACK: desktop-style does not give us implicitIndicatorWidth, so guess a gridUnit
                // drop once we no longer care about desktop-style compatibility
                implicitWidth: comboBoxTextMetrics.advanceWidth + Math.round (Math.max(implicitIndicatorWidth, Kirigami.Units.gridUnit * 1.5)) + spacing + leftPadding + rightPadding

                onActivated: index => {
                    kcm.settings.wallpaperPluginId = model[index]["id"]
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
