import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic
import QtQuick.Layouts
import StreamMenu 1.0
import StreamingPreferences 1.0

Window {
    id: panel
    objectName: "streamControlPanel"
    visible: StreamMenu.menuOpen
    transientParent: null
    flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.Tool
    title: "LumiRelay 光跃 · 串流控制"
    color: "transparent"
    width: Math.min(424, screen ? screen.width - 16 : 424)
    height: Math.min(484, screen ? screen.height - 32 : 484)
    Theme { id: theme }

    property var state: ({})
    readonly property var video: state.video || ({})
    property int page: 0
    property int draftWidth: 1920
    property int draftHeight: 1080
    property int draftFps: 60
    property int draftKbps: 25000
    property bool rejected: false
    property bool confirmQuit: false
    readonly property bool dirty: !!state.width && (state.width !== draftWidth ||
            state.height !== draftHeight || state.fpsTarget !== draftFps || state.kbps !== draftKbps)
    readonly property int recommended: Math.max(500, Math.min(500000,
        StreamingPreferences.getDefaultBitrate(draftWidth, draftHeight, draftFps, StreamingPreferences.enableYUV444)))
    readonly property var sizes: {
        const values = [[1280,720],[1920,1080],[2560,1440],[3840,2160]]
        if (state.width && !values.some(v => v[0] === state.width && v[1] === state.height))
            values.push([state.width, state.height])
        return values
    }
    readonly property var rates: {
        const values = [30,60,90,120,144,165,240]
        if (state.fpsTarget && !values.includes(state.fpsTarget)) values.push(state.fpsTarget)
        return values
    }

    function measurement(value, suffix, digits) {
        return typeof value === "number" && isFinite(value) ? value.toFixed(digits) + suffix : "—"
    }
    function mbps(kbps) { return Number((kbps / 1000).toFixed(3)).toString() }
    function resetDraft() {
        rejected = false
        draftWidth = state.width || 1920
        draftHeight = state.height || 1080
        draftFps = state.fpsTarget || 60
        draftKbps = state.kbps || 25000
    }
    function chooseSize(index) {
        draftWidth = sizes[index][0]
        draftHeight = sizes[index][1]
        rejected = false
    }
    function openPanel(snapshot) {
        state = snapshot
        resetDraft()
        page = state.diagnostic ? 1 : 0
        confirmQuit = false
        const target = Qt.application.screens.find(s => s.name === state.screenName)
        if (target) screen = target
        if (screen) {
            x = Math.round(screen.virtualX + (screen.width - width) / 2)
            y = Math.round(screen.virtualY + (screen.height - height) / 2)
        }
    }
    function closePanel() {
        if (confirmQuit) confirmQuit = false
        else StreamMenu.closeMenu()
    }
    onVisibleChanged: {
        if (visible) {
            openPanel(StreamMenu.snapshot())
            raise()
            requestActivate()
        } else {
            state = ({})
            confirmQuit = false
        }
    }
    onClosing: function(event) { event.accepted = false; StreamMenu.closeMenu() }
    onPageChanged: { confirmQuit = false; body.contentY = 0 }
    Timer {
        interval: 1000; repeat: true; running: panel.visible && StreamMenu.menuOpen
        onTriggered: panel.state = StreamMenu.snapshot()
    }
    Shortcut { autoRepeat: false; sequence: StreamingPreferences.menuShortcut; onActivated: StreamMenu.closeMenu() }
    Shortcut { autoRepeat: false; sequence: "Escape"; onActivated: panel.closePanel() }

    component Caption: Label {
        font.family: theme.fontFamily
        font.pixelSize: 14
        color: theme.text
        elide: Text.ElideRight
        textFormat: Text.PlainText
    }
    component Segments: Rectangle {
        id: group
        property var labels
        property int selection
        property string category
        signal chosen(int index)
        width: parent.width; height: 39
        radius: 11; color: theme.surfaceAlt
        Row {
            anchors.fill: parent; anchors.margins: 3
            Repeater {
                model: group.labels
                delegate: Button {
                    id: part
                    required property int index
                    required property string modelData
                    readonly property bool selected: group.selection === index
                    width: parent.width / group.labels.length
                    height: parent.height
                    focusPolicy: Qt.StrongFocus
                    enabled: !(group.category === "页面" && panel.state.diagnostic && index === 0)
                    Accessible.name: group.category + " " + modelData
                    Accessible.checkable: true
                    Accessible.checked: selected
                    contentItem: Caption {
                        text: part.modelData
                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                        color: !part.enabled ? theme.borderStrong : part.selected ? theme.primary : theme.textSecondary
                        font.weight: part.selected ? Font.DemiBold : Font.Normal
                        font.pixelSize: group.labels.length >= 7 ? 13 : 14
                    }
                    padding: 0
                    background: Rectangle {
                        color: part.selected ? theme.surface : part.hovered ? theme.surfaceHover : "transparent"
                        border.color: part.visualFocus ? theme.primary : theme.border
                        border.width: part.visualFocus ? 2 : part.selected ? 1 : 0; radius: 8
                    }
                    onClicked: group.chosen(index)
                }
            }
        }
    }
    component Detail: Item {
        property string title
        property string value
        width: parent.width; height: 36
        Caption { text: parent.title; anchors.verticalCenter: parent.verticalCenter; color: theme.textSecondary }
        Caption {
            text: parent.value; anchors.verticalCenter: parent.verticalCenter; anchors.right: parent.right
            horizontalAlignment: Text.AlignRight; width: parent.width - 98; font.weight: Font.DemiBold
        }
        Rectangle { anchors.bottom: parent.bottom; height: 1; width: parent.width; color: theme.borderSoft }
    }

    Rectangle {
        anchors.fill: parent; radius: 20; color: theme.surface; border.color: theme.borderStrong
        Item {
            id: header
            x: 20; y: 10; width: parent.width - 40; height: 57
            MouseArea { anchors.fill: parent; onPressed: panel.startSystemMove() }
            Caption {
                font.pixelSize: 19; font.weight: Font.DemiBold
                text: panel.state.device || "串流控制"
                width: parent.width - 66; y: 2
            }
            Caption {
                text: (panel.state.route || "连接中") + "   ·   " +
                      panel.measurement(panel.state.rtt, " ms", 0) + "   ·   " +
                      panel.measurement(panel.video.fps, " FPS", 1)
                width: parent.width - 58; y: 31; font.pixelSize: 13; color: theme.textSecondary
            }
            BrandButton {
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                width: 36; height: 34; label: "×"; fontSize: 21
                Accessible.name: "返回串流"; onClicked: StreamMenu.closeMenu()
            }
        }
        Segments {
            id: tabs
            x: 20; y: 77; width: parent.width - 40
            labels: ["画质与帧率", "连接信息", "快捷控制"]
            category: "页面"; selection: panel.page
            onChosen: index => panel.page = index
        }
        Flickable {
            id: body
            anchors.top: tabs.bottom; anchors.topMargin: 10
            anchors.bottom: footer.top; anchors.bottomMargin: 8
            x: 20; width: parent.width - 40; clip: true
            contentHeight: panel.page === 0 ? quality.height : panel.page === 1 ? details.height : actions.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: body.contentHeight > body.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
            Column {
                id: quality
                visible: panel.page === 0
                width: body.width; spacing: 7
                Detail { title: "分辨率"; value: panel.draftWidth + " × " + panel.draftHeight; height: 27 }
                Segments {
                    category: "分辨率"
                    labels: panel.sizes.map((s,i) => i === 4 ? "原设置" : s[1] + "p")
                    selection: panel.sizes.findIndex(s => s[0] === panel.draftWidth && s[1] === panel.draftHeight)
                    onChosen: index => panel.chooseSize(index)
                }
                Detail { title: "目标帧率"; value: panel.draftFps + " FPS"; height: 27 }
                Segments {
                    category: "帧率"
                    labels: panel.rates.map(v => String(v)); selection: panel.rates.indexOf(panel.draftFps)
                    onChosen: index => { panel.draftFps = panel.rates[index]; panel.rejected = false }
                }
                Item {
                    width: parent.width; height: 35
                    Caption { text: "视频码率"; anchors.verticalCenter: parent.verticalCenter }
                    BrandButton {
                        anchors.horizontalCenter: parent.horizontalCenter; height: 34
                        label: "建议 " + panel.mbps(panel.recommended) + " Mbps"
                        quiet: true; fontSize: 13
                        onClicked: panel.draftKbps = panel.recommended
                    }
                    Caption {
                        text: panel.mbps(panel.draftKbps) + " Mbps"
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; font.weight: Font.DemiBold
                    }
                }
                RowLayout {
                    width: parent.width; height: 34; spacing: 7
                    BrandButton {
                        label: "−"; Accessible.name: "降低 0.5 Mbps"; width: 36; height: 32; fontSize: 18
                        enabled: panel.draftKbps > 500; onClicked: panel.draftKbps = Math.max(500,panel.draftKbps - 500)
                    }
                    Slider {
                        id: bitrate
                        Accessible.name: "视频码率，单位 Mbps"
                        Layout.fillWidth: true; from: 0; to: 1
                        // Give low bitrates finer pointer control.
                        value: Math.sqrt(Math.max(0, panel.draftKbps - 500) / 499500)
                        onMoved: panel.draftKbps = Math.round(value * value * 999 + 1) * 500
                        background: Rectangle {
                            x: bitrate.leftPadding; y: (bitrate.height-height)/2; height: 5
                            width: bitrate.availableWidth; radius: 3; color: theme.border
                            Rectangle { width: parent.width * bitrate.visualPosition; height: parent.height; radius: 3; color: theme.action }
                        }
                        handle: Rectangle {
                            width: 20; height: 20; radius: 10
                            x: bitrate.leftPadding + bitrate.visualPosition * (bitrate.availableWidth - width)
                            y: (bitrate.height-height)/2
                            color: theme.action; border.color: bitrate.visualFocus ? theme.text : theme.surface; border.width: 2
                        }
                    }
                    BrandButton {
                        label: "+"; Accessible.name: "提高 0.5 Mbps"; width: 36; height: 32; fontSize: 18
                        enabled: panel.draftKbps < 500000; onClicked: panel.draftKbps = Math.min(500000,panel.draftKbps + 500)
                    }
                }
                Caption {
                    width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; font.pixelSize: 13
                    text: panel.rejected ? "暂时无法切换，请检查连接或恢复当前设置。" :
                          "应用后会短暂中断画面，自动重连当前应用。实际画质取决于主机和网络。"
                    color: panel.rejected ? theme.danger : theme.textSecondary
                }
            }
            Column {
                id: details
                visible: panel.page === 1
                width: body.width
                Detail { title: "视频画面"; value: (panel.video.width ? panel.video.width + " × " + panel.video.height : "—") + "  ·  " + (panel.state.codec || "—") }
                Detail { title: "接收 / 渲染"; value: panel.measurement(panel.video.received_fps, "", 1) + " / " + panel.measurement(panel.video.fps, " FPS", 1) }
                Detail { title: "实测 / 目标"; value: panel.measurement(panel.video.video_mbps, "", 1) + " / " + panel.measurement(panel.state.kbps / 1000, " Mbps", 1) }
                Detail { title: "网络丢帧"; value: panel.measurement(panel.video.network_frame_drop_percent, "%", 2) }
                Detail { title: "往返延迟"; value: panel.measurement(panel.state.rtt," ms",0) }
                Detail { title: "解码 / 排队"; value: panel.measurement(panel.video.decode_ms, "", 1) + " / " + panel.measurement(panel.video.queue_ms, " ms", 1) }
                Detail { title: "主机处理"; value: panel.measurement(panel.video.host_processing_ms," ms",1) }
                Caption {
                    topPadding: 10; width: parent.width; font.pixelSize: 13; color: theme.textSecondary
                    text: "每秒刷新，暂无有效样本时显示「—」。"
                }
            }
            Column {
                id: actions
                visible: panel.page === 2
                width: body.width; spacing: 8
                BrandButton {
                    width: parent.width; height: 44
                    label: "性能统计  ·  " + (StreamMenu.statsOverlayEnabled ? "已开启" : "已关闭")
                    onClicked: StreamMenu.toggleStatsOverlay()
                }
                BrandButton {
                    width: parent.width; height: 44
                    label: "鼠标模式  ·  " + (StreamMenu.absoluteMouseMode ? "绝对坐标" : "相对位移")
                    onClicked: StreamMenu.toggleMouseMode()
                }
                BrandButton {
                    width: parent.width; height: 44; label: "切换全屏 / 窗口"
                    onClicked: { StreamMenu.closeMenu(); StreamMenu.toggleFullScreen() }
                }
                BrandButton { width: parent.width; height: 44; label: "最小化"; onClicked: StreamMenu.minimizeWindow() }
                BrandButton {
                    width: parent.width; height: 44; visible: !panel.confirmQuit
                    label: "断开串流"; onClicked: panel.confirmQuit = true
                }
                Caption {
                    visible: panel.confirmQuit; color: theme.danger
                    width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone
                    text: StreamingPreferences.quitAppAfter ? "确认断开串流并退出远端应用？" : "确认断开当前串流？"
                }
                Caption {
                    text: "菜单快捷键   " + StreamingPreferences.menuShortcut + "    ·    Esc 返回"
                    font.pixelSize: 13; color: theme.textSecondary
                }
            }
        }
        RowLayout {
            id: footer
            x: 20; width: parent.width - 40; height: 40; spacing: 10
            anchors.bottom: parent.bottom; anchors.bottomMargin: 17
            BrandButton {
                label: panel.confirmQuit ? "取消" : panel.dirty ? "恢复当前" : "返回串流"
                Layout.fillWidth: true; Layout.fillHeight: true
                onClicked: {
                    if (panel.confirmQuit) panel.confirmQuit = false
                    else if (panel.dirty) panel.resetDraft()
                    else StreamMenu.closeMenu()
                }
            }
            BrandButton {
                objectName: "applyStreamQuality"
                label: panel.confirmQuit ? "确认断开" : panel.page === 0 ? "应用并重连" : "查看修改"
                visible: panel.page === 0 || panel.confirmQuit || panel.dirty
                enabled: panel.confirmQuit || (panel.dirty && !panel.state.diagnostic)
                Layout.fillWidth: true; Layout.fillHeight: true; accent: enabled
                onClicked: {
                    if (panel.confirmQuit) { StreamMenu.quitStream(); return }
                    if (panel.page !== 0) { panel.page = 0; return }
                    if (!StreamMenu.applyQuality(panel.draftWidth, panel.draftHeight, panel.draftFps, panel.draftKbps)) {
                        panel.page = 0
                        panel.rejected = true
                    }
                }
            }
        }
    }
}
