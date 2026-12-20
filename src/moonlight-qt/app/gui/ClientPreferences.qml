import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import StreamingPreferences 1.0

ScrollView {
    id: page
    objectName: "偏好设置"
    contentWidth: availableWidth
    clip: true
    property bool advanced: false
    contentHeight: options.implicitHeight + 32
    Theme { id: theme }
    readonly property var prefs: StreamingPreferences
    function setPref(key, value) { prefs[key] = value; prefs.save() }
    component Section: Label {
        Layout.topMargin: 12
        color: theme.text; font.bold: true; font.pixelSize: 17
        Layout.leftMargin: 3; Layout.bottomMargin: 4
    }
    component SettingRow: Rectangle {
        id: group
        default property alias editors: fields.data
        property string title
        Layout.fillWidth: true
        implicitHeight: Math.max(54,fields.implicitHeight+16)
        radius: 11; color: theme.surface
        border.color: theme.borderSoft
        property RowLayout row: RowLayout {
            id: fields
            parent: group
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 12
            spacing: 8
            Label {
                text: group.title; Layout.fillWidth: true; Layout.minimumWidth: 70
                color: group.enabled ? theme.text : theme.textTertiary
                wrapMode: Text.Wrap; font.pixelSize: 14
            }
        }
    }
    component Option: ComboBox {
        id: choice
        Layout.preferredWidth: 208
        implicitHeight: 36
        Accessible.name: parent && parent.parent ? parent.parent.title : ""
        palette.button: theme.surfaceAlt
        background: Rectangle {
            radius: theme.radiusControl
            color: choice.hovered ? theme.surfaceHover : theme.surfaceAlt
            border.color: choice.activeFocus ? theme.primary : theme.border
        }
        indicator: Image {
            x: choice.width - width - 10
            y: (choice.height - height) / 2
            source: "qrc:/res/chevron.svg"
            sourceSize: Qt.size(16,16)
            Accessible.ignored: true
        }
    }
    component PreferenceSwitch: Switch {
        id: toggle
        Accessible.name: parent && parent.parent ? parent.parent.title : ""
        indicator: Rectangle {
            implicitWidth: 38; implicitHeight: 21
            x: toggle.leftPadding; y: (toggle.height - height) / 2
            radius: 11
            color: toggle.checked ? theme.action : theme.borderStrong
            border.color: toggle.activeFocus ? theme.text : theme.border
            Rectangle {
                width: 15; height: 15; radius: 8
                y: 3; x: toggle.checked ? 20 : 3
                color: theme.actionText
                Behavior on x { enabled: theme.motion; NumberAnimation { duration: 145; easing.type: Easing.OutCubic } }
            }
        }
    }
    ColumnLayout {
        id: options
        x: Math.max(24, (page.availableWidth-width)/2); y: 2
        width: Math.min(760, page.availableWidth - 48); spacing: 5
        Section { text: "画面与声音" }
        Label {
            Layout.fillWidth: true; Layout.leftMargin: 3; Layout.bottomMargin: 6
            font.pixelSize: 14; color: theme.textSecondary; wrapMode: Text.Wrap
            text: !page.prefs.streamingMenuEnabled ? "开启下方的串流菜单，即可在连接时调整画质和帧率。" :
                  ("串流时" + (page.prefs.showMenuTab ? "点左侧悬浮按钮或" : "") +
                   "按 " + page.prefs.menuShortcut + "，可调整分辨率、帧率和码率，查看连接信息。")
        }
        SettingRow {
            title: "声道"
            Option { model: ["立体声", "5.1 环绕声", "7.1 环绕声"]; currentIndex: page.prefs.audioConfig; onActivated: page.setPref("audioConfig", currentIndex) }
        }
        SettingRow {
            title: "显示模式"
            Option { model: ["独占全屏", "无边框全屏", "窗口"]; currentIndex: page.prefs.windowMode; onActivated: page.setPref("windowMode", currentIndex) }
        }
        Section { text: "菜单与输入" }
        SettingRow {
            title: "串流菜单"
            PreferenceSwitch { checked: page.prefs.streamingMenuEnabled; onToggled: page.setPref("streamingMenuEnabled", checked) }
        }
        SettingRow {
            enabled: page.prefs.streamingMenuEnabled
            title: "显示侧边菜单按钮"
            PreferenceSwitch { checked: page.prefs.showMenuTab; onToggled: page.setPref("showMenuTab", checked) }
        }
        SettingRow {
            enabled: page.prefs.streamingMenuEnabled
            title: "菜单快捷键"
            ComboBox {
                id: modifier
                model: ["无修饰键", "Ctrl + Shift", "Ctrl + Alt"]
                readonly property var prefixes: ["", "Ctrl+Shift+", "Ctrl+Alt+"]
                currentIndex: Math.max(0, prefixes.indexOf(page.prefs.menuShortcut.replace(/F\d+$/, "")))
                onActivated: page.setPref("menuShortcut", prefixes[currentIndex] + functionKey.currentText)
            }
            ComboBox {
                id: functionKey
                model: ["F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12"]
                currentIndex: Math.max(0, model.indexOf(page.prefs.menuShortcut.split("+").pop()))
                onActivated: page.setPref("menuShortcut", modifier.prefixes[modifier.currentIndex] + currentText)
            }
        }
        SettingRow {
            title: "鼠标输入"
            Option { model: ["桌面 · 绝对坐标", "游戏 · 相对位移"]; currentIndex: page.prefs.absoluteMouseMode ? 0 : 1; onActivated: page.setPref("absoluteMouseMode", currentIndex === 0) }
        }
        SettingRow {
            title: "Win 键与系统快捷键"
            Option {
                model: ["保留在本机", "全屏时发给被控端", "串流聚焦时发给被控端"]
                currentIndex: page.prefs.captureSysKeysMode
                onActivated: page.setPref("captureSysKeysMode", currentIndex)
            }
        }
        Label { Layout.topMargin: 8; Layout.bottomMargin: 8; Layout.fillWidth: true; wrapMode: Text.Wrap; color: theme.textSecondary; text: "指针锁定时可按 " + page.prefs.menuShortcut + " 打开菜单。画面设置在下次串流时生效。" }
        BrandButton { label: page.advanced ? "收起高级选项" : "展开高级选项"; onClicked: page.advanced = !page.advanced }
        ColumnLayout {
            visible: page.advanced
            Layout.fillWidth: true
            SettingRow {
                title: "视频编码"
                Option {
                    model: ["自动", "H.264", "HEVC", "AV1"]
                    readonly property var codecs: [0, 1, 2, 4]
                    currentIndex: page.prefs.videoCodecConfig === 3 ? 2 : codecs.indexOf(page.prefs.videoCodecConfig)
                    onActivated: page.setPref("videoCodecConfig", codecs[currentIndex])
                }
            }
            SettingRow {
                title: "解码器"
                Option { model: ["自动", "硬件", "软件"]; currentIndex: page.prefs.videoDecoderSelection; onActivated: page.setPref("videoDecoderSelection", currentIndex) }
            }
            Repeater {
                model: [
                    ["enableVsync", "垂直同步"], ["framePacing", "帧节奏控制"], ["enableHdr", "HDR"],
                    ["enableYUV444", "YUV 4:4:4"], ["playAudioOnHost", "同时在被控端播放声音"],
                    ["muteOnFocusLoss", "后台静音"], ["showPerformanceOverlay", "默认显示性能统计"],
                    ["enableMdns", "发现局域网电脑"], ["reverseScrollDirection", "反向滚动"],
                    ["swapMouseButtons", "交换鼠标左右键"], ["backgroundGamepad", "后台接收手柄输入"]
                ]
                SettingRow {
                    required property var modelData
                    id: advancedRow
                    title: modelData[1]
                    PreferenceSwitch { checked: page.prefs[advancedRow.modelData[0]]; onToggled: page.setPref(advancedRow.modelData[0], checked) }
                }
            }
            BrandButton { label: "其他设备与平台选项"; onClicked: navigateTo("qrc:/gui/SettingsView.qml", SettingsView) }
        }
        Item { implicitHeight: 28 }
    }
}
