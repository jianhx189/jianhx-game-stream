import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import MslinkTunnel 1.0
import ComputerManager 1.0

Dialog {
    id: dialog
    property bool autoConnect: true
    property var candidate: null
    property var offered: null
    property bool switchApproved: false
    property var result4: null
    property var result6: null
    property int selected: 0
    readonly property bool have4: !!offered && offered.route !== "public-ipv6"
    readonly property bool have6: !!offered && !!(offered.ip6 || offered.alt6 || offered.route === "public-ipv6")
    readonly property bool choosing: step === "checking" || step === "routes"
    readonly property int recommended: bestRoute(result4, result6)
    readonly property string name4: offered && offered.alt6 ? "FRP 中转" : "IPv4 直连"
    property string savedEndpoint: ""
    property string oldName: ""
    property bool canRecheck: false
    property string newName: ""
    property string action: ""
    property string problem: ""
    property string step: "import"
    property string pairingId: ""
    property bool startupDiscovery: autoConnect
    readonly property bool busy: ["checking", "connecting", "discovering", "pairing"].includes(step)

    modal: true
    closePolicy: busy && !choosing ? Popup.NoAutoClose : Popup.CloseOnEscape
    title: choosing ? "选择连接线路" : step === "import" ? "导入邀请链接" : step === "recheck" ? "重新检测线路" : step === "switch" ? "切换设备" : "连接设备"
    width: Math.min(510, parent.width - 32)
    anchors.centerIn: parent
    padding: 24
    Theme { id: theme }
    header: Label {
        text: dialog.title
        color: theme.text
        font.pixelSize: 19
        font.bold: true
        leftPadding: 24
        topPadding: 22
        bottomPadding: 0
    }
    background: Rectangle { radius: 19; color: theme.surface; border.color: theme.border }
    palette.windowText: theme.text
    palette.text: theme.text
    palette.buttonText: theme.text
    palette.button: theme.surfaceAlt
    palette.base: theme.canvas

    function beginImport() {
        if (busy) return
        resetSelection()
        step = "import"
        link.clear()
        open()
        link.forceActiveFocus()
    }
    function resetSelection() {
        candidate = null
        offered = null
        MslinkTunnel.cancelPathChecks()
        result4 = null
        result6 = null
        selected = 0
        switchApproved = false
        savedEndpoint = ""
        canRecheck = false
        oldName = ""
        newName = ""
        action = ""
        problem = ""
    }
    function openInvitation(data, confirmed) {
        if (busy) return
        resetSelection()
        startupDiscovery = false
        candidate = data
        link.clear()
        if (data.probe || data.alt6 || data.ip6 || data.route === "public-ipv6") {
            offered = data
            switchApproved = confirmed
            checkRoutes()
        } else chooseRoute(MslinkTunnel.matchesInvitation(data), confirmed)
    }
    function bestRoute(a, b) {
        if (a && a.connected) return 4
        if (b && b.connected) return 6
        if (!b || !b.ready) return a && a.ready ? 4 : 0
        if (!a || !a.ready || !a.checked) return 6
        if (a.received !== b.received) return a.received > b.received ? 4 : 6
        return b.ms <= a.ms + 3 ? 6 : 4
    }
    function checkRoutes() {
        if (!offered) return
        problem = ""
        selected = 0
        result4 = null
        result6 = null
        step = "checking"
        open()
        MslinkTunnel.checkPaths(offered, savedEndpoint)
    }
    function useRoute() {
        const r = selected === 6 ? result6 : result4
        if (!offered || step !== "routes" || !selected || !r || !r.ready) return
        candidate = Object.assign({}, offered)
        if (selected === 6) {
            if (offered.alt6) {
                candidate.ip = offered.alt6.ip
                candidate.tcp = offered.alt6.tcp
                candidate.udp = offered.alt6.udp
            } else candidate.ip = offered.ip6 || offered.ip
            candidate.route = "public-ipv6"
        }
        delete candidate.ip6
        delete candidate.alt6
        delete candidate.probe
        problem = ""
        chooseRoute(MslinkTunnel.matchesInvitation(candidate), switchApproved)
    }
    function routeDetail(r) {
        if (!r) return "正在检查 TCP 握手和 UDP 回程…"
        if (r.credentialError) return "本机连接配置无法读取，请重新导入邀请"
        if (r.invalid) return "地址或端口无效，请重新生成邀请"
        if (r.connected) return r.udpOk ? "正在使用 · UDP 已连通" : "正在使用 · UDP 暂未确认"
        const hello = r.tcpOk ? "TCP 通过" : "TCP 未通过"
        if (!r.checked) return hello + "   ·   旧版邀请，连接后确认 UDP"
        return hello + "   ·   UDP " + r.received + "/3" + (r.udpOk ? "   ·   往返 " + r.ms + " ms" : "   ·   无回包")
    }
    function routeHelp() {
        if (step === "checking") return "正在检查连接，约需 3 秒。"
        if (!recommended) {
            if ((result4 && result4.credentialError) || (result6 && result6.credentialError))
                return "本机保存的线路已变更或不可用，请重新导入邀请。"
            if ((result4 && result4.tcpOk) || (result6 && result6.tcpOk))
                return "TCP 已通，但 UDP 无应答。请核对 UDP 映射、防火墙和邀请是否已更新。"
            if ((result4 && result4.udpOk) || (result6 && result6.udpOk))
                return "UDP 已通，请检查 TCP 端口，或确认被控端是否已连接其他设备。"
            if (have6 && !have4) return "请确认两端支持 IPv6，且被控端允许 TCP 和 UDP 入站。"
            return "请确认被控端在线并检查端口，或改用局域网或 FRP 邀请。"
        }
        const picked = selected === 6 ? result6 : result4
        if (picked && picked.connected) return "已连接这台设备，可以直接继续。"
        if (picked && !picked.checked) return "旧版邀请只验证了 TCP，UDP 将在连接后确认。"
        if (picked && picked.received < 3) return "部分探测包没有收到应答，建议重新检测或更换线路。"
        return have4 && have6 ? "已根据回包次数和延迟推荐线路。你也可以自行选择。"
                             : "线路已通过检测。小包延迟仅供参考，实际流畅度以串流为准。"
    }
    function openSaved(endpoint, name, nextAction) {
        if (busy) return
        resetSelection()
        startupDiscovery = false
        savedEndpoint = endpoint
        newName = name
        action = nextAction === "routes" ? "connect" : nextAction
        canRecheck = !!MslinkTunnel.savedPaths(endpoint).ip
        if (nextAction === "routes") recheckSaved()
        else chooseRoute(MslinkTunnel.localServiceEndpoint === endpoint, false)
    }
    function recheckSaved() {
        offered = MslinkTunnel.savedPaths(savedEndpoint)
        if (!offered.ip) {
            offered = null
            problem = "未找到保存的线路，请重新导入邀请。"
            step = "failed"
            open()
            return
        }
        problem = ""
        if (MslinkTunnel.tunnelUp && MslinkTunnel.localServiceEndpoint === savedEndpoint) {
            step = "recheck"
            open()
        } else checkRoutes()
    }
    function confirmRecheck() {
        if (step !== "recheck" || window.activeStream) return
        if (MslinkTunnel.localServiceEndpoint === savedEndpoint) MslinkTunnel.disconnectTunnel()
        checkRoutes()
    }
    function chooseRoute(same, confirmed) {
        open()
        if (same && MslinkTunnel.tunnelUp) {
            discover()
        } else if (!confirmed && !same && MslinkTunnel.tunnelUp) {
            oldName = window.connectedDeviceName() || MslinkTunnel.server
            step = "switch"
        } else {
            connectSelected()
        }
    }
    function submit() {
        const parsed = MslinkTunnel.parseInvitation(link.text)
        if (!parsed.ip) {
            problem = "链接无效。请从被控端复制完整邀请。"
            return
        }
        openInvitation(parsed, false)
    }
    function connectSelected() {
        problem = savedEndpoint ? MslinkTunnel.connectDevice(savedEndpoint, offered ? selected : 0)
                                 : MslinkTunnel.connectInvitation(candidate)
        if (problem) {
            step = "failed"
            return
        }
        step = "connecting"
        advance()
    }
    function discover() {
        step = "discovering"
        ComputerManager.addInvitedHost(MslinkTunnel.localServiceEndpoint, MslinkTunnel.expectedDevice())
    }
    function advance() {
        if (step !== "connecting") return
        if (MslinkTunnel.tunnelUp) discover()
        else if (!MslinkTunnel.connecting && MslinkTunnel.lastError) {
            problem = MslinkTunnel.lastError
            MslinkTunnel.disconnectTunnel()
            step = "failed"
        }
    }
    function finish(id) {
        const next = action
        step = "done"
        close()
        if (next) Qt.callLater(window.showConnectedDevice, id, next)
    }

    Connections {
        target: MslinkTunnel
        function onPathChecked(ipv6, result) {
            if (dialog.step !== "checking" || !dialog.offered) return
            if (ipv6) dialog.result6 = result
            else dialog.result4 = result
            if ((dialog.have4 && !dialog.result4) || (dialog.have6 && !dialog.result6)) return
            dialog.selected = dialog.bestRoute(dialog.result4, dialog.result6)
            dialog.step = "routes"
        }
        function onStateChanged() {
            dialog.advance()
            if (dialog.startupDiscovery && MslinkTunnel.tunnelUp && !dialog.visible) {
                dialog.startupDiscovery = false
                ComputerManager.addInvitedHost(MslinkTunnel.localServiceEndpoint, MslinkTunnel.expectedDevice())
            }
        }
    }
    Connections {
        target: ComputerManager
        function onInvitedHostReady(endpoint, id, paired, error) {
            if (endpoint !== MslinkTunnel.localServiceEndpoint) return
            if (dialog.step !== "discovering") {
                if (id && !MslinkTunnel.expectedDevice()) MslinkTunnel.rememberDevice(id)
                return
            }
            if (error) {
                MslinkTunnel.disconnectTunnel()
                dialog.problem = error
                dialog.step = "failed"
                return
            }
            const saveError = MslinkTunnel.rememberDevice(id, dialog.offered || ({}))
            if (saveError) dialog.problem = saveError
            if (paired) {
                if (!saveError || dialog.action) dialog.finish(id)
                else dialog.step = "saved"
            } else if (dialog.candidate && dialog.candidate.pair) {
                dialog.step = "pairing"
                dialog.pairingId = id
                ComputerManager.pairInvitedHost(id, endpoint, dialog.candidate.pair, dialog.candidate.cert)
            } else if (dialog.action) {
                dialog.finish(id)
            } else {
                dialog.step = "manual"
            }
        }
        function onInvitationPairingFinished(id, error) {
            if (dialog.step !== "pairing" || id !== dialog.pairingId) return
            if (error) {
                dialog.problem = error
                dialog.step = "manual"
            } else if (dialog.problem) {
                dialog.step = "saved"
            } else {
                dialog.finish(id)
            }
        }
    }
    Component.onCompleted: {
        if (autoConnect && MslinkTunnel.tunnelUp) {
            startupDiscovery = false
            ComputerManager.addInvitedHost(MslinkTunnel.localServiceEndpoint, MslinkTunnel.expectedDevice())
        }
    }
    onClosed: {
        link.clear()
        resetSelection()
        step = "import"
    }

    contentItem: ColumnLayout {
        spacing: 12
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: theme.textSecondary
            font.pixelSize: 14
            lineHeight: 1.28
            text: {
                switch (dialog.step) {
                case "import": return "粘贴被控端生成的链接。邀请含连接凭据，请妥善保管。"
                case "checking":
                case "routes": return dialog.routeHelp()
                case "recheck": return "「" + dialog.newName + "」当前已连接。重新检测需要先断开，选好线路后再连接。"
                case "switch": return "设备「" + dialog.oldName + "」当前已连接。要断开它并连接" +
                                      (dialog.newName ? "「" + dialog.newName + "」" : "邀请中的设备") + "吗？"
                case "connecting": return "正在连接被控端…"
                case "discovering": return "正在识别设备…"
                case "pairing": return "正在完成首次配对…"
                case "manual": return "设备已添加。打开设备菜单选择「连接」可完成 PIN 配对。"
                case "saved": return "设备已连接。"
                default: return "连接未完成。"
                }
            }
        }
        Repeater {
            model: dialog.choosing ? [6, 4] : []
            delegate: AbstractButton {
                id: line
                required property int modelData
                readonly property bool v6: modelData === 6
                readonly property var result: v6 ? dialog.result6 : dialog.result4
                readonly property bool chosen: dialog.selected === modelData
                readonly property string routeName: v6 ? "IPv6 直连" : dialog.name4
                readonly property bool ready: !!result && !!result.ready
                visible: v6 ? dialog.have6 : dialog.have4
                enabled: ready && dialog.step === "routes"
                Layout.fillWidth: true
                implicitHeight: 75
                padding: 14
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.name: routeName + " " + dialog.routeDetail(result)
                onClicked: dialog.selected = modelData
                background: Rectangle {
                    radius: 10
                    color: line.chosen ? theme.selected : line.hovered ? theme.surfaceHover : theme.canvas
                    border.color: line.activeFocus ? theme.primary : line.chosen ? theme.primary : theme.border
                    border.width: line.chosen || line.activeFocus ? 2 : 1
                    Behavior on color { enabled: theme.motion; ColorAnimation { duration: 100 } }
                }
                contentItem: RowLayout {
                    spacing: 12
                    Rectangle {
                        width: 16; height: 16; radius: 8
                        color: "transparent"
                        border.color: line.chosen ? theme.primary : line.ready ? theme.textSecondary : theme.borderStrong
                        Rectangle {
                            anchors.centerIn: parent
                            width: 8; height: 8; radius: 4
                            visible: line.chosen
                            color: theme.primary
                        }
                    }
                    ColumnLayout {
                        spacing: 6
                        Layout.fillWidth: true
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: line.routeName; color: theme.text; font.pixelSize: 15; font.bold: true }
                            Item { Layout.fillWidth: true }
                            Label {
                                color: !line.result ? theme.primary : line.ready ? theme.success : theme.warning
                                font.pixelSize: 13
                                text: !line.result ? "检测中" : !line.ready ? "未通过" : line.result.connected ? "已连接"
                                      : !line.result.checked ? "仅 TCP" : dialog.step === "routes" && dialog.recommended === line.modelData && dialog.have4 && dialog.have6 ? "推荐" : "可用"
                            }
                        }
                        Label {
                            text: dialog.routeDetail(line.result)
                            Layout.fillWidth: true
                            color: theme.textSecondary
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: dialog.step === "import"
            TextField {
                id: link
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                leftPadding: 12
                placeholderText: "粘贴邀请链接"
                placeholderTextColor: theme.textTertiary
                color: theme.text
                Accessible.name: "被控端邀请链接"
                background: Rectangle {
                    radius: theme.radiusControl
                    color: theme.canvas
                    border.color: link.activeFocus ? theme.primary : theme.border
                }
                echoMode: TextInput.Password
                selectByMouse: true
                onTextEdited: dialog.problem = ""
                onAccepted: if (text.trim()) dialog.submit()
            }
            BrandButton {
                quiet: true
                label: link.text.length ? "清空" : "粘贴"
                onClicked: {
                    link.forceActiveFocus()
                    if (link.text.length) link.clear()
                    else link.paste()
                    dialog.problem = ""
                }
            }
        }
        BusyIndicator { visible: dialog.busy && !dialog.choosing; running: visible; Layout.alignment: Qt.AlignHCenter }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: theme.danger
            text: dialog.problem
            visible: text.length > 0
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !dialog.busy || dialog.choosing
            BrandButton {
                visible: dialog.step === "routes" || (dialog.step === "failed" && (!!dialog.offered || dialog.canRecheck))
                quiet: true
                label: dialog.step === "failed" && dialog.canRecheck ? "重新选线" : "重新检测"
                onClicked: dialog.savedEndpoint ? dialog.recheckSaved() : dialog.checkRoutes()
            }
            Item { Layout.fillWidth: true }
            BrandButton {
                label: ["switch","recheck"].includes(dialog.step) ? "继续当前连接" : dialog.step === "checking" ? "取消检测" : "关闭"
                onClicked: dialog.close()
            }
            BrandButton {
                visible: dialog.step === "routes"
                label: dialog.selected === 6 ? "连接 IPv6" : dialog.selected === 4 ? (dialog.have4 && dialog.offered.alt6 ? "连接 FRP" : "连接 IPv4") : "连接"
                enabled: dialog.selected !== 0
                accent: true
                onClicked: dialog.useRoute()
            }
            BrandButton {
                visible: dialog.step === "recheck"
                label: "断开并检测"
                enabled: !window.activeStream
                onClicked: dialog.confirmRecheck()
            }
            BrandButton {
                visible: ["import", "switch", "failed"].includes(dialog.step)
                label: dialog.step === "import" ? "导入并连接" : dialog.step === "switch" ? "断开并连接" : "重试"
                enabled: dialog.step !== "import" || link.text.trim().length > 0
                accent: true
                onClicked: dialog.step === "import" ? dialog.submit() : dialog.connectSelected()
            }
        }
    }
}
