#include <winsock2.h>
#include <ws2tcpip.h>
#include <QtWidgets>
#include <QtNetwork>
#include <windows.h>
#include <iphlpapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <cmath>
#include "ui_components.h"
#include "host_setup.h"
#include "invitation_pairing.h"
#include "network_probe.h"
#include "upnp_mapping.h"
#include "nat_pmp.h"
#include "link_health.h"

static QString number(QJsonValue value, int precision = 1, const QString &suffix = {}) {
    return value.isDouble() && std::isfinite(value.toDouble())
        ? QString::number(value.toDouble(), 'f', precision) + suffix : QStringLiteral("—");
}

class Console final : public QMainWindow {
    enum Route { Undetected, Lan, PublicIpv4, Frp, PublicIpv6 };
    QWidget *v6Fields = nullptr;
    QComboBox *addresses6 = nullptr;
    QLabel *status6 = nullptr;
    QPushButton *enable6 = nullptr, *disable6 = nullptr;
    QCheckBox *dualInvite = nullptr;
    QString root;
    QStackedWidget *pages = nullptr;
    QLabel *headline = nullptr, *subtitle = nullptr, *heroTitle = nullptr, *heroDetail = nullptr;
    QLabel *sessionCount = nullptr, *lastUpdate = nullptr, *quality = nullptr, *notice = nullptr;
    QLabel *serviceState = nullptr, *runtimeState = nullptr, *deviceDetail = nullptr;
    Ui::Metric *rtt = nullptr, *fps = nullptr, *traffic = nullptr, *drop = nullptr;
    Ui::Metric *decode = nullptr, *queue = nullptr, *render = nullptr, *hostProcessing = nullptr;
    Ui::Metric *jitter = nullptr, *tcpFlows = nullptr, *udpFlows = nullptr, *reconnects = nullptr;
    Ui::Metric *queued = nullptr, *drops = nullptr, *probes = nullptr, *errors = nullptr;
    Ui::Metric *receivedFps = nullptr, *bitrate = nullptr, *resolution = nullptr;
    Ui::Trend *sendTrend = nullptr, *receiveTrend = nullptr, *rttTrend = nullptr, *queueTrend = nullptr;
    QTableWidget *devices = nullptr, *eventsTable = nullptr;
    QPlainTextEdit *logs = nullptr;
    QComboBox *logKind = nullptr, *eventLevel = nullptr;
    QSpinBox *tcp = nullptr, *udp = nullptr, *timeout = nullptr;
    QToolButton *advancedConfig = nullptr;
    QPushButton *save = nullptr;
    QTimer timer, clipboardTimer, checkDeadline;
    QProcess selfCheck;
    QSystemTrayIcon *tray = nullptr;
    QAction *trayStatus = nullptr;
    bool exiting = false, trayHintShown = false;
    DWORD clipboardSequence = 0;
    QLabel *routeArtwork = nullptr;
    QFrame *sideRail = nullptr;
    InvitationPairing pairing{this};
    QPushButton *serviceNav = nullptr, *checkButton = nullptr;
    QLabel *checkResult = nullptr, *stepHint = nullptr, *routeStatus = nullptr;
    QLabel *summary = nullptr, *setupNotice = nullptr, *mappingStatus = nullptr;
    QWidget *automaticFields = nullptr, *lanFields = nullptr, *directFields = nullptr, *frpFields = nullptr;
    QTabBar *templateMode = nullptr;
    QComboBox *manualRoute = nullptr;
    QLabel *automaticResult = nullptr, *directMapping = nullptr;
    QPushButton *detectAutomatic = nullptr, *detectDirect = nullptr, *verifyDirect = nullptr;
    QPushButton *mapWithUpnp = nullptr, *stopUpnpRenewal = nullptr;
    QCheckBox *automaticMapping = nullptr;
    QLabel *upnpStatus = nullptr;
    NetworkProbe networkProbe{this};
    NetworkProbe::Discovery network;
    Route automaticRoute = Undetected;
    bool networkBusy = false, mappingBusy = false;
    QString portCheckResult;
    QString verifiedRoute;
    QString upnpLeaseKey;
    QPushButton *mapWithPmp = nullptr;
    bool pmpAvailable = false, igdAvailable = false, pmpLease = false;
    QElapsedTimer addressRefresh;
    QCheckBox *frp6Invite = nullptr;
    LinkHealth linkHealth;
    QLabel *qualitySummary = nullptr, *qualityAdvice = nullptr;
    QLabel *bestPath = nullptr;
    QPushButton *pickV6 = nullptr;
    QTimer upnpRenewal;
    QElapsedTimer verificationAge, lastPublicCheck;
    QCheckBox *advancedMapping = nullptr;
    QWidget *mappingFields = nullptr;
    QComboBox *lanAddress = nullptr;
    QLineEdit *publicAddress = nullptr;
    QSpinBox *publicTcp = nullptr, *publicUdp = nullptr, *privateTcp = nullptr, *privateUdp = nullptr;
    QAction *copyEndpoint = nullptr;
    QPushButton *copyConnection = nullptr, *frpCopy = nullptr;
    QFrame *setupFooter = nullptr;
    QPushButton *applyMapping = nullptr;
    QString connectionAddress, frpTemplate;
    int connectionTcp = 0, connectionUdp = 0;
    HANDLE actionHandle = nullptr;
    QString pending;
    QJsonObject previous, current;
    double sendMbps = std::numeric_limits<double>::quiet_NaN();
    double receiveMbps = std::numeric_limits<double>::quiet_NaN();
    bool identityLimited = false;
    qint64 previousHistoryMs = 0;

    QString cfg(const QString &file, const QString &key, const QString &fallback) const {
        QFile f(root + "/" + file);
        if (!f.open(QIODevice::ReadOnly)) return fallback;
        QString result = fallback;
        for (auto line : QString::fromUtf8(f.readAll()).split('\n')) {
            line = line.trimmed();
            if (line.startsWith('#') || line.startsWith(';')) continue;
            const int index = line.indexOf('=');
            if (index <= 0 || line.left(index).trimmed().compare(key, Qt::CaseInsensitive) != 0) continue;
            auto value = line.mid(index + 1);
            const auto comment = value.indexOf('#');
            if (comment >= 0) value.truncate(comment);
            result = value.trimmed();
        }
        return result;
    }

    bool listening(int port, const QString &expected, const QHostAddress &address = {}, DWORD owner = 0) {
        DWORD size = 0;
        GetExtendedTcpTable(nullptr, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0);
        QByteArray buffer(int(size), 0);
        if (GetExtendedTcpTable(buffer.data(), &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0) != NO_ERROR) return false;
        auto table = reinterpret_cast<PMIB_TCPTABLE_OWNER_PID>(buffer.data());
        for (DWORD i = 0; i < table->dwNumEntries; ++i)
            if (ntohs((u_short)table->table[i].dwLocalPort) == port &&
                (!owner || table->table[i].dwOwningPid == owner) &&
                (address.isNull() || !table->table[i].dwLocalAddr || ntohl(table->table[i].dwLocalAddr) == address.toIPv4Address()) &&
                processMatches(table->table[i].dwOwningPid, expected)) return true;
        return false;
    }

    bool processMatches(qint64 pid, const QString &expected = "mslink.exe") {
        identityLimited = false;
        if (pid <= 0 || pid > MAXDWORD) return false;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, DWORD(pid));
        if (!process) {
            if (GetLastError() != ERROR_ACCESS_DENIED) return false;
            HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if (snapshot == INVALID_HANDLE_VALUE) return false;
            PROCESSENTRY32W entry{};
            entry.dwSize = sizeof(entry);
            bool alive = false;
            if (Process32FirstW(snapshot, &entry)) do {
                if (entry.th32ProcessID == DWORD(pid) && QString::fromWCharArray(entry.szExeFile).compare(QFileInfo(expected).fileName(), Qt::CaseInsensitive) == 0) {
                    alive = true;
                    break;
                }
            } while (Process32NextW(snapshot, &entry));
            CloseHandle(snapshot);
            identityLimited = alive;
            return alive;
        }
        wchar_t path[32768];
        DWORD length = 32768;
        const bool ok = QueryFullProcessImageNameW(process, 0, path, &length);
        CloseHandle(process);
        return ok && QDir::cleanPath(QString::fromWCharArray(path, length)).compare(QDir::cleanPath(root + "/" + expected), Qt::CaseInsensitive) == 0;
    }

    QString redact(QString text) {
        text.replace(QRegularExpression("(?im)^.*(?:password|sunshine_pass|token|authorization|private.key).*?$"), "[凭据行已隐藏]");
        text.replace(QRegularExpression("\\b(?:\\d{1,3}\\.){3}\\d{1,3}\\b"), "[IP]");
        return text;
    }

    QString logText() {
        QFile file(root + "/" + logKind->currentData().toString());
        if (!file.open(QIODevice::ReadOnly)) return "暂无日志。服务启动后会生成对应记录。";
        if (file.size() > 96000) file.seek(file.size() - 96000);
        return redact(QString::fromUtf8(file.readAll()));
    }

    QPushButton *button(const QString &text, std::function<void()> callback, const char *kind = nullptr) {
        auto *result = Ui::button(text, kind);
        connect(result, &QPushButton::clicked, this, callback);
        return result;
    }

    void exitHost() {
        if (!isVisible()) openConsole();
        if (actionHandle || mappingBusy) {
            QMessageBox::information(this, "MiniStream", "请等待当前服务操作或端口映射完成后再退出。");
            return;
        }
        action("shutdown", "all");
    }

    void action(const QString &verb, const QString &component, const QString &bind6 = "off") {
        if (actionHandle) { notice->setText("上一项管理操作尚未完成。"); return; }
        if (!QFile::exists(root + "/mslink.exe") || !QFile::exists(root + "/_internal/gui-action.ps1")) {
            notice->setText("请从完整安装包安装被控端，再运行管理操作。");
            return;
        }
        if (verb == "save" && tcp->value() == udp->value()) {
            notice->setText("TCP 和 UDP 端口必须不同。");
            return;
        }
        QString prompt;
        if (verb == "shutdown") prompt = "退出后将停止本机的 Sunshine 和串流隧道，断开当前连接。下次登录启动设置保持不变。确认退出？";
        if (verb == "save") prompt = "保存后请重启相关服务。端口有变动时，请更新主控端、FRP 映射及防火墙规则。是否保存？";
        if (verb == "restart" || verb == "stop") prompt = "此操作会中断当前远程连接。是否继续？";
        if (verb == "ipv6") {
            if (bind6 != "off" && !NetworkProbe::ipv6Candidates().contains(bind6)) return;
            if (bind6 != "off" && !HostSetup::validPassword(cfg("mslink-host.ini","password",""),12)) {
                setupNotice->setText("请先设置至少 12 位的独立隧道口令。"); return;
            }
            prompt = (bind6 == "off" ? QString("关闭 IPv6 监听。") :
                QString("在 %1 开启公网 IPv6 监听，仅使用现有隧道的 TCP 和 UDP 端口。媒体流未加密，请仅分享给可信设备。").arg(bind6))
                + "将重启隧道并中断当前连接，是否继续？";
        }
        if (verb == "firewall") prompt = "将为 mslink 更新当前配置端口对应的 TCP 与 UDP 入站放行规则。是否继续？";
        if (!prompt.isEmpty() && QMessageBox::question(this, "MiniStream", prompt) != QMessageBox::Yes) return;
        const auto owner = reinterpret_cast<HWND>(winId());
        if (verb == "password") {
            actionHandle = HostSetup::elevate(QCoreApplication::applicationFilePath(),
                "--change-password --root " + HostSetup::quotePath(root), owner, SW_SHOWNORMAL);
        } else {
            const auto args = "-NoProfile -ExecutionPolicy Bypass -File " + HostSetup::quotePath(root + "/_internal/gui-action.ps1")
                + " -Root " + HostSetup::quotePath(root) + " -Action " + verb + " -Component " + component
                + " -TcpPort " + QString::number(tcp->value()) + " -UdpPort " + QString::number(udp->value())
                + " -TimeoutMs " + QString::number(timeout->value())
                + (verb == "ipv6" ? " -Bind6 " + bind6 : QString());
            actionHandle = HostSetup::elevate(HostSetup::powerShell(), args, owner, SW_HIDE);
        }
        if (!actionHandle) {
            const auto message = GetLastError() == ERROR_CANCELLED ? "已取消管理员授权。" : "无法启动管理操作，请检查 Windows 权限。";
            notice->setText(message);
            if (verb == "shutdown") QMessageBox::warning(this, "未退出 MiniStream", message);
            if (verb == "password" || verb == "ipv6") setupNotice->setText(message);
            return;
        }
        if (verb == "shutdown") {
            notice->setText("正在停止 Sunshine 和串流隧道…");
            pending = verb;
            save->setEnabled(false);
            return;
        }
        if (verb=="ipv6") setupNotice->setText("正在更新 IPv6 监听并重启隧道…");
        pending = verb;
        save->setEnabled(false);
        notice->setText("管理操作正在进行。");
    }

    void exportReport() {
        const auto path = QFileDialog::getSaveFileName(this, "导出诊断报告", QDir::homePath() + "/MiniStream-diagnostics.txt", "Text (*.txt)");
        if (path.isEmpty()) return;
        QJsonObject safe = current;
        safe.remove("device_name");
        safe.remove("peer_report_json");
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(("MiniStream | Powered by jianhx2026\n" + QDateTime::currentDateTime().toString(Qt::ISODate) + "\n"
                + serviceState->text() + "\n" + QString::fromUtf8(QJsonDocument(safe).toJson()) + "\n" + logText()).toUtf8());
            notice->setText(file.commit() ? "报告已保存。分享前请人工检查域名、IPv6 和设备信息。" : "报告保存失败。");
        }
    }

    QWidget *makePage(const QString &description) {
        auto *page = new QWidget;
        page->setAttribute(Qt::WA_StyledBackground, false);
        auto *layout = new QVBoxLayout(page);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(16);
        if (!description.isEmpty()) {
            auto *detail = Ui::text(description, "muted");
            detail->setWordWrap(true);
            layout->addWidget(detail);
        }
        return page;
    }

    QWidget *hero(const QString &title, const QString &detail) {
        auto *card = Ui::card();
        auto *layout = new QHBoxLayout(card);
        layout->setContentsMargins(22, 18, 22, 18);
        auto *labels = new QVBoxLayout;
        heroTitle = Ui::text(title, "heroTitle");
        heroDetail = Ui::text(detail, "muted");
        heroDetail->setWordWrap(true);
        labels->addWidget(heroTitle);
        labels->addWidget(heroDetail);
        layout->addLayout(labels, 1);
        quality = Ui::text("LIVE / 等待数据", "pill");
        heroTitle->setWordWrap(true);
        layout->addWidget(quality, 0, Qt::AlignTop);
        return card;
    }

    QWidget *trendCard(const QString &title, Ui::Trend **trend, const QColor &color, const QString &unit) {
        auto *card = Ui::card();
        auto *layout = new QVBoxLayout(card);
        layout->setContentsMargins(18, 14, 18, 14);
        auto *row = new QHBoxLayout;
        row->addWidget(Ui::text(title, "sectionTitle"));
        row->addStretch();
        row->addWidget(Ui::text("真实采样 · 1 秒间隔", "small"));
        layout->addLayout(row);
        *trend = new Ui::Trend(color, unit);
        layout->addWidget(*trend);
        return card;
    }

    QWidget *connectedDevices() {
        auto *list = Ui::card();
        auto *layout = new QVBoxLayout(list);
        layout->setContentsMargins(20, 16, 20, 16);
        auto *row = new QHBoxLayout;
        row->addWidget(Ui::text("当前设备", "sectionTitle"));
        row->addStretch();
        sessionCount = Ui::text("—", "small");
        row->addWidget(sessionCount);
        layout->addLayout(row);
        devices = new QTableWidget(0, 4);
        devices->setHorizontalHeaderLabels({"设备 / 会话", "传输模式", "连接时长", "状态"});
        devices->verticalHeader()->hide();
        devices->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
        for (int i = 1; i < 4; ++i) devices->horizontalHeader()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
        devices->setEditTriggers(QAbstractItemView::NoEditTriggers);
        devices->setSelectionBehavior(QAbstractItemView::SelectRows);
        devices->setFocusPolicy(Qt::NoFocus);
        devices->setShowGrid(false);
        devices->setMaximumHeight(92);
        layout->addWidget(devices);
        deviceDetail = Ui::text("等待新版隧道提供会话数据。监听状态不代表已经连接。", "muted");
        deviceDetail->setWordWrap(true);
        layout->addWidget(deviceDetail);
        return list;
    }

    QWidget *qualityPage() {
        auto *page = makePage({});
        auto *review = Ui::card();
        auto *reviewLayout = new QVBoxLayout(review);
        reviewLayout->setContentsMargins(18, 14, 18, 14);
        qualitySummary = Ui::text("等待串流", "connectionLabel");
        qualityAdvice = Ui::text("", "muted");
        for (auto *label : {qualitySummary, qualityAdvice}) {
            label->setWordWrap(true);
            reviewLayout->addWidget(label);
        }
        page->layout()->addWidget(review);
        page->layout()->addWidget(mediaMetrics());
        page->layout()->addWidget(Ui::text("链路与趋势", "sectionTitle"));
        auto *metricHost = new QWidget;
        metricHost->setStyleSheet("background:transparent");
        auto *grid = new QGridLayout(metricHost);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(12);
        jitter = new Ui::Metric("心跳抖动", "隧道控制面抖动，非完整网络测量", Ui::Primary);
        tcpFlows = new Ui::Metric("活动 TCP 流", "信令、配置与 Moonlight 服务", Ui::Accent);
        udpFlows = new Ui::Metric("活动 UDP 流", "实时媒体与控制数据流", Ui::Success);
        queued = new Ui::Metric("发送队列", "每个发送队列上限 4 MiB", Ui::Warning);
        reconnects = new Ui::Metric("隧道重连", "TCP 隧道累计重连次数", Ui::Accent);
        drops = new Ui::Metric("本地丢弃", "未就绪、超限或重放拒绝", Ui::Warning);
        probes = new Ui::Metric("主控 UDP 探测 / 应答", "主控端累计值，不能换算为媒体丢包率", Ui::Primary);
        errors = new Ui::Metric("认证拒绝 / 回包错误", "无效包不会更新重放窗口", Ui::Danger);
        rtt = new Ui::Metric("往返延迟", "隧道心跳", Ui::Primary);
        traffic = new Ui::Metric("主机发送速率", "TCP 与 UDP 有效吞吐", Ui::Success);
        const QList<Ui::Metric *> metrics{rtt, jitter, traffic, queued, tcpFlows, udpFlows, reconnects, drops, probes, errors};
        for (int i = 0; i < metrics.size(); ++i) grid->addWidget(metrics[i], i / 3, i % 3);
        page->layout()->addWidget(metricHost);
        auto *chartHost = new QWidget;
        chartHost->setStyleSheet("background:transparent");
        auto *charts = new QGridLayout(chartHost);
        charts->setContentsMargins(0, 0, 0, 0);
        charts->setSpacing(12);
        charts->addWidget(trendCard("发送吞吐", &sendTrend, Ui::Success, "Mbps"), 0, 0);
        charts->addWidget(trendCard("接收吞吐", &receiveTrend, Ui::Primary, "Mbps"), 0, 1);
        charts->addWidget(trendCard("隧道 RTT", &rttTrend, Ui::Accent, "ms"), 1, 0);
        charts->addWidget(trendCard("发送队列", &queueTrend, Ui::Warning, "KiB"), 1, 1);
        page->layout()->addWidget(chartHost);
        auto *events = Ui::card();
        auto *layout = new QVBoxLayout(events);
        layout->setContentsMargins(18, 14, 18, 14);
        auto *row = new QHBoxLayout;
        row->addWidget(Ui::text("连接事件", "sectionTitle"));
        row->addStretch();
        eventLevel = new QComboBox;
        eventLevel->addItems({"全部级别", "提示与警告", "仅警告"});
        connect(eventLevel, &QComboBox::currentTextChanged, this, [this] { populateEvents(); });
        row->addWidget(eventLevel);
        layout->addLayout(row);
        eventsTable = new QTableWidget(0, 3);
        eventsTable->setHorizontalHeaderLabels({"时间", "级别", "事件"});
        eventsTable->verticalHeader()->hide();
        eventsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        eventsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
        eventsTable->setSelectionMode(QAbstractItemView::NoSelection);
        eventsTable->setMaximumHeight(180);
        layout->addWidget(eventsTable);
        page->layout()->addWidget(events);
        qobject_cast<QVBoxLayout *>(page->layout())->addStretch();
        return page;
    }

    QWidget *mediaMetrics() {
        auto *page = makePage({});
        page->layout()->addWidget(Ui::text("当前串流", "sectionTitle"));
        auto *metricHost = new QWidget;
        metricHost->setStyleSheet("background:transparent");
        auto *grid = new QGridLayout(metricHost);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(12);
        receivedFps = new Ui::Metric("接收帧率", "到达主控端的视频帧速率", Ui::Primary);
        fps = new Ui::Metric("实际渲染帧率", "主控端实际呈现的视频帧", Ui::Accent);
        bitrate = new Ui::Metric("视频码率", "当前编码媒体平均码率", Ui::Success);
        resolution = new Ui::Metric("视频分辨率", "当前解码器实际输入尺寸", Ui::Primary);
        drop = new Ui::Metric("网络丢帧", "最终无法恢复的视频帧，不是 IP 丢包率", Ui::Warning);
        decode = new Ui::Metric("解码耗时", "主控端每帧平均解码时间", Ui::Primary);
        queue = new Ui::Metric("帧排队耗时", "呈现节奏等待，不等同于网络延迟", Ui::Accent);
        render = new Ui::Metric("渲染耗时", "主控端每帧平均渲染时间", Ui::Success);
        hostProcessing = new Ui::Metric("主机处理", "有上报时的主机处理耗时", Ui::Accent);
        const QList<Ui::Metric *> metrics{receivedFps, fps, bitrate, resolution, drop, decode, queue, render, hostProcessing};
        for (int i = 0; i < metrics.size(); ++i) grid->addWidget(metrics[i], i / 3, i % 3);
        page->layout()->addWidget(metricHost);
        return page;
    }

    void copyText(const QString &text, bool credential, const QString &label = QStringLiteral("内容"))
    {
        if (text.isEmpty()) { setupNotice->setText("请先填写或选择有效的连接地址。"); return; }
        const auto owner = reinterpret_cast<HWND>(winId());
        if (!credential) {
            QApplication::clipboard()->setText(text);
            setupNotice->setText(QStringLiteral("已复制%1。").arg(label));
            return;
        }
        if (clipboardSequence) HostSetup::clearCredential(owner, clipboardSequence);
        clipboardSequence = HostSetup::copyCredential(owner, text);
        if (!clipboardSequence) { setupNotice->setText("剪贴板被占用，请稍后重试。"); return; }
        setupNotice->setText(QStringLiteral("已复制%1 · 60 秒后清除剪贴板。").arg(label));
        clipboardTimer.start(60000);
    }

    QString settingsKey(const QString &name) const
    {
        return "host/" + QString::fromLatin1(QCryptographicHash::hash(root.toCaseFolded().toUtf8(),
            QCryptographicHash::Sha256).toHex()) + '/' + name;
    }

    Route selectedRoute() const
    {
        return templateMode->currentIndex() == 0 ? automaticRoute : Route(manualRoute->currentData().toInt());
    }

    void selectManualRoute(Route route)
    {
        manualRoute->setCurrentIndex(manualRoute->findData(int(route)));
        templateMode->setCurrentIndex(1);
    }

    QString mappingAddress() const
    {
        const auto bind = cfg("mslink-host.ini", "bind", "0.0.0.0");
        const auto route = NetworkProbe::uplink(bind);
        if (route.local.isNull() || (!network.localIp.isEmpty() && route.local.toString() != network.localIp)) return {};
        return route.local.toString();
    }

    QString directRouteKey(int tcpPort, int udpPort, const QString &local) const
    {
        return QString("%1|%2|%3|%4").arg(network.publicIp, local).arg(tcpPort).arg(udpPort);
    }

    QHostAddress upnpGateway(const QHostAddress &local) const
    {
        if (local.protocol() != QAbstractSocket::IPv4Protocol) return {};
        return NetworkProbe::uplink(local.toString()).gateway;
    }

    bool upnpTunnelReady(int tcpPort, int udpPort, const QHostAddress &local)
    {
        const auto pid = DWORD(current.value("pid").toInteger());
        const auto age = QDateTime::currentMSecsSinceEpoch() - current.value("updated_unix_ms").toInteger();
        if (!pid || age < 0 || age >= 5000 || !listening(tcpPort, "mslink.exe", local, pid)) return false;
        DWORD size = 0;
        GetExtendedUdpTable(nullptr, &size, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0);
        QByteArray buffer(int(size), 0);
        if (GetExtendedUdpTable(buffer.data(), &size, FALSE, AF_INET, UDP_TABLE_OWNER_PID, 0) != NO_ERROR) return false;
        const auto *table = reinterpret_cast<const MIB_UDPTABLE_OWNER_PID *>(buffer.constData());
        for (DWORD i = 0; i < table->dwNumEntries; ++i) {
            const auto &row = table->table[i];
            if (row.dwOwningPid == pid && ntohs(u_short(row.dwLocalPort)) == udpPort &&
                (!row.dwLocalAddr || ntohl(row.dwLocalAddr) == local.toIPv4Address())) return true;
        }
        return false;
    }

    void requestMapping(bool renewing = false, bool pmp = false, bool automatic = false)
    {
        if (actionHandle && pending == "shutdown") return;
        if (renewing && networkBusy) { upnpRenewal.start(1500); return; }
        if (renewing) pmp = pmpLease;
        if (!renewing && !(pmp ? mapWithPmp : mapWithUpnp)->isEnabled()) return;
        if (!renewing && !automatic && pmp) {
            const QString prompt = QString("向本机网关申请 TCP %1 和 UDP %2 同端口映射，租期 5 分钟，运行时自动续租。"
                "媒体流未加密，仅向可信设备分享。是否继续？").arg(connectionTcp).arg(connectionUdp);
            if (QMessageBox::question(this, "使用 NAT-PMP", prompt, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
        }
        if (selectedRoute() != PublicIpv4) {
            if (renewing) verifiedRoute.clear();
            upnpLeaseKey.clear();
            refreshSetup();
            return;
        }
        const int tcpPort = connectionTcp, udpPort = connectionUdp;
        const QHostAddress local(mappingAddress());
        const QHostAddress gateway = upnpGateway(local);
        const auto key = directRouteKey(tcpPort, udpPort, local.toString());
        const auto leaseKey = key + '|' + gateway.toString();
        if (renewing && upnpLeaseKey != leaseKey) {
            verifiedRoute.clear();
            upnpLeaseKey.clear();
            upnpStatus->setText("网络或端口已变更，旧映射将随租约到期。");
            refreshSetup();
            return;
        }
        upnpRenewal.stop();
        upnpLeaseKey.clear();
        if (gateway.isNull()) upnpStatus->setText("没有找到与当前网卡同网段的 IPv4 网关，可改用 FRP。");
        else if (pmp && (!NetworkProbe::publicIpv4(QHostAddress(network.publicIp)) || local == QHostAddress(network.publicIp)))
            upnpStatus->setText("请先重新检测公网 IPv4。");
        else if (!HostSetup::validPassword(cfg("mslink-host.ini", "password", ""), 12))
            upnpStatus->setText("请先设置至少 12 位的独立隧道口令，再向外网开放端口。");
        else if (!upnpTunnelReady(tcpPort, udpPort, local))
            upnpStatus->setText("请先启动被控端隧道，并确认当前 TCP 和 UDP 端口都已监听。");
        else {
            networkBusy = mappingBusy = true;
            if (!renewing) verifiedRoute.clear();
            const QString method = pmp ? "NAT-PMP" : "UPnP";
            upnpStatus->setText(renewing ? "正在续租 " + method + " 映射…" : "正在通过 " + method + " 申请临时映射…");
            refreshSetup();
            auto completed = [this, key, leaseKey, renewing, pmp, method](const UpnpMapping::Result &result) {
                    mappingBusy = false;
                    networkBusy = false;
                    if (!result.problem.isEmpty()) {
                        upnpStatus->setText(result.problem);
                        if (renewing) verifiedRoute.clear();
                    } else {
                        upnpStatus->setText(result.ownsMapping ? method + " 映射已确认，控制台运行时自动续租。"
                            : "路由器已有对应端口映射，已复用原规则。");
                        if (result.ownsMapping && selectedRoute() == PublicIpv4) {
                            pmpLease = pmp;
                            upnpLeaseKey = leaseKey;
                            upnpRenewal.start(result.renewalSeconds * 1000);
                        }
                    }
                    refreshSetup();
                    if (result.problem.isEmpty() && !renewing && verifyDirect->isEnabled()) {
                        const int delay = lastPublicCheck.isValid() ? int(qMax<qint64>(0, 4400 - lastPublicCheck.elapsed())) : 0;
                        QTimer::singleShot(delay, this, [this, key] {
                            if (key == directRouteKey(connectionTcp, connectionUdp, mappingAddress())) checkPublicPorts();
                        });
                    }
            };
            if (pmp) {
                NatPmp::map(this, NetworkProbe::uplink(local.toString()), QHostAddress(network.publicIp),
                            quint16(tcpPort), quint16(udpPort), [completed](const NatPmp::Result &r) {
                    completed({r.problem, r.renewalSeconds > 0, r.renewalSeconds, r.wan});
                });
                return;
            }
            QSettings settings;
            const auto ownership = settingsKey("connection/upnpOwner");
            auto owner = settings.value(ownership).toString();
            if (owner.isEmpty()) {
                owner = "MiniStream-" + QUuid::createUuid().toString(QUuid::Id128).left(12);
                settings.setValue(ownership, owner);
            }
            auto *mapper = new UpnpMapping(local, gateway, QHostAddress(network.publicIp), tcpPort, udpPort, owner,
                                            completed, this);
            mapper->start();
            return;
        }
        if (renewing) verifiedRoute.clear();
        refreshSetup();
    }

    void reloadV6()
    {
        const QSignalBlocker block(addresses6);
        addressRefresh.start();
        const auto configured = cfg("mslink-host.ini","bind6","off");
        addresses6->clear();
        addresses6->addItems(NetworkProbe::ipv6Candidates());
        if (addresses6->findText(configured)>=0) addresses6->setCurrentText(configured);
        if (!addresses6->count()) addresses6->setPlaceholderText("未检测到公网 IPv6");
    }

    bool listening6(const QString& ip,int tcpPort,int udpPort) const
    {
        const DWORD pid = DWORD(current.value("pid").toInteger());
        const auto age = QDateTime::currentMSecsSinceEpoch() - current.value("updated_unix_ms").toInteger();
        if (!pid || age<0 || age>=5000 || !NetworkProbe::ipv6Candidates().contains(ip)) return false;
        const auto bytes = QHostAddress(ip).toIPv6Address();
        DWORD length=0;
        GetExtendedTcpTable(nullptr,&length,FALSE,AF_INET6,TCP_TABLE_OWNER_PID_LISTENER,0);
        QByteArray tcpData(int(length),0);
        if (!length || GetExtendedTcpTable(tcpData.data(),&length,FALSE,AF_INET6,TCP_TABLE_OWNER_PID_LISTENER,0)!=NO_ERROR) return false;
        const auto* table=reinterpret_cast<const MIB_TCP6TABLE_OWNER_PID*>(tcpData.constData());
        bool found=false;
        for (DWORD i=0; i<table->dwNumEntries; ++i) {
            const auto& row=table->table[i];
            if (row.dwOwningPid==pid && ntohs(u_short(row.dwLocalPort))==tcpPort &&
                memcmp(row.ucLocalAddr,bytes.c,16)==0) {found=true;break;}
        }
        if (!found) return false;
        length=0;
        GetExtendedUdpTable(nullptr,&length,FALSE,AF_INET6,UDP_TABLE_OWNER_PID,0);
        QByteArray udpData(int(length),0);
        if (!length || GetExtendedUdpTable(udpData.data(),&length,FALSE,AF_INET6,UDP_TABLE_OWNER_PID,0)!=NO_ERROR) return false;
        const auto* udpTable=reinterpret_cast<const MIB_UDP6TABLE_OWNER_PID*>(udpData.constData());
        for (DWORD i=0; i<udpTable->dwNumEntries; ++i) {
            const auto& row=udpTable->table[i];
            if (row.dwOwningPid==pid && ntohs(u_short(row.dwLocalPort))==udpPort &&
                memcmp(row.ucLocalAddr,bytes.c,16)==0) return true;
        }
        return false;
    }

    void detectNetwork(bool automatic)
    {
        if (networkBusy) return;
        verifiedRoute.clear();
        network = {};
        pmpAvailable = igdAvailable = false;
        reloadV6();
        portCheckResult.clear();
        if (upnpLeaseKey.isEmpty()) upnpStatus->clear();
        networkBusy = true;
        if (automatic) automaticRoute = Undetected;
        automaticResult->setText("正在向 MiniStream 检测服务查询出口 IPv4 和 STUN UDP 响应…");
        refreshSetup();
        networkProbe.discover([this, automatic](const NetworkProbe::Discovery &result) {
            const QHostAddress local(result.localIp);
            const auto gateway = upnpGateway(local);
            if (gateway.isNull()) { completeDetection(result, automatic, {}, {}); return; }
            automaticResult->setText("正在核对网关 " + gateway.toString() + " 的 WAN、UPnP 和 NAT-PMP 支持…");
            struct GatewayInfo { int pending = 2; QHostAddress igd, pmp; };
            auto state = std::make_shared<GatewayInfo>();
            const auto finish = [this, result, automatic, gateway, state] {
                if (--state->pending) return;
                pmpAvailable = !result.publicIp.isEmpty() && state->pmp == QHostAddress(result.publicIp);
                igdAvailable = !result.publicIp.isEmpty() && state->igd == QHostAddress(result.publicIp);
                const bool pmpMismatch = NetworkProbe::publicIpv4(state->pmp) && state->pmp != QHostAddress(result.publicIp);
                const auto wan = state->igd.isNull() || pmpMismatch ? state->pmp : state->igd;
                completeDetection(result, automatic, gateway, wan);
            };
            NatPmp::inspect(this, NetworkProbe::uplink(result.localIp), [state,finish](const NatPmp::Result &answer) {
                state->pmp = answer.wan;
                finish();
            });
            auto *reader = new UpnpMapping(local, gateway, QHostAddress(result.publicIp), 0, 0, {},
                [state, finish](const UpnpMapping::Result &answer) {
                    state->igd = answer.wan;
                    finish();
                }, this);
            reader->inspectWan();
        }, cfg("mslink-host.ini","bind","0.0.0.0"));
    }

    void completeDetection(const NetworkProbe::Discovery &result, bool automatic,
                           const QHostAddress &gateway, const QHostAddress &wan)
    {
        network = result;
        networkBusy = false;
        const QSignalBlocker blocker(lanAddress);
        HostSetup::populateLanAddresses(lanAddress, cfg("mslink-host.ini", "bind", "0.0.0.0"));
        const auto lan = mappingAddress();
        QStringList lines;
        if (!lan.isEmpty()) {
            auto text = "本机直连 IPv4 · " + lan;
            if (!gateway.isNull()) text += "  /  网关 " + gateway.toString();
            if (!wan.isNull()) text += "  /  WAN " + wan.toString();
            if (igdAvailable) text += "  /  UPnP";
            if (pmpAvailable) text += "  /  NAT-PMP";
            lines << text;
        }
        const bool mismatch = !network.publicIp.isEmpty() &&
            ((!network.stunIp.isEmpty() && network.stunIp != network.publicIp) ||
             (NetworkProbe::publicIpv4(wan) && wan.toString() != network.publicIp));
        if (lan.isEmpty() || mismatch) {
            lines << (mismatch ? QString("出口不一致（HTTPS %1，STUN %2）。请检查代理或多线路，已暂停公网映射。")
                .arg(network.publicIp, network.stunIp.isEmpty() ? "无响应" : network.stunIp)
                : QString("未找到可用的直连网卡或网络已切换，请重新检测。"));
            portCheckResult = lines.last();
            network.publicIp.clear();
            pmpAvailable = igdAvailable = false;
            automaticRoute = Undetected;
        } else if (network.publicIp.isEmpty()) {
            lines << "未确认公网 IPv4。可尝试 IPv6 或已配置的 FRP。";
            portCheckResult = lines.last();
            automaticRoute = Undetected;
        } else {
            if (!automatic) lines << "出口 IPv4 · " + network.publicIp;
            automaticRoute = PublicIpv4;
        }
        if (!mismatch && !lan.isEmpty()) {
            if (network.stunIp.isEmpty())
                lines << "STUN UDP 未收到响应，暂时无法判断 P2P 条件。";
            else if (network.stunIp != lan)
                lines << "STUN 已发现 NAT 映射，直连能力仍需实测。";
            else
                lines << "STUN UDP 可达，网卡与出口 IPv4 一致。可先验证公网直连。";
        }
        if (addresses6->count() && automaticRoute==Undetected) automaticRoute=PublicIpv6;
        automaticResult->setText(lines.join('\n'));
        refreshSetup();
        if (automatic && automaticRoute == PublicIpv4) checkPublicPorts(automaticMapping->isChecked());
    }

    void checkPublicPorts(bool allowMapping = false)
    {
        if (networkBusy || !verifyDirect->isEnabled()) return;
        const int tcpPort = cfg("mslink-host.ini", "tcp_port", "14738").toInt();
        const int udpPort = cfg("mslink-host.ini", "udp_port", "14739").toInt();
        const auto key = directRouteKey(tcpPort, udpPort, mappingAddress());
        networkBusy = true;
        lastPublicCheck.start();
        verifiedRoute.clear();
        portCheckResult = "正在从外网校验 TCP 和 UDP…";
        refreshSetup();
        networkProbe.check(network.publicIp, tcpPort, udpPort, [this, key, allowMapping](const NetworkProbe::PortCheck &result) {
            networkBusy = false;
            if (!result.error.isEmpty()) portCheckResult = result.error;
            else {
                portCheckResult = QString("外网校验 · TCP %1 · UDP %2")
                    .arg(result.tcp ? "通过" : "未通过", result.udp ? "通过" : "未通过");
                if (result.tcp && result.udp) {
                    verifiedRoute = key;
                    verificationAge.start();
                    QTimer::singleShot(300001, this, [this] { refreshSetup(); });
                } else {
                    portCheckResult += "。核对映射和防火墙后重试。若无法映射，可改用 FRP。";
                }
            }
            refreshSetup();
            // Only an opt-in detection run can write a mapping. Prefer IGD (it can
            // inspect an existing rule). Never try a second protocol after a write.
            if (allowMapping && automaticMapping->isChecked() && result.error.isEmpty() && (!result.tcp || !result.udp) &&
                key == directRouteKey(connectionTcp,connectionUdp,mappingAddress()))
                requestMapping(false, pmpAvailable && !igdAvailable, true);
        });
    }

    void refreshSetup()
    {
        const bool automatic = templateMode->currentIndex() == 0;
        const auto route = selectedRoute();
        const bool frp = route == Frp;
        const bool direct = route == PublicIpv4;
        const bool v6 = route == PublicIpv6;
        const bool custom = frp && advancedMapping->isChecked();
        automaticFields->setVisible(automatic);
        manualRoute->setVisible(!automatic);
        lanFields->setVisible(route == Lan);
        directFields->setVisible(direct);
        v6Fields->setVisible(v6 || (automatic && (addresses6->count() || cfg("mslink-host.ini","bind6","off")!="off")));
        frpFields->setVisible(frp);
        connectionAddress = frp ? publicAddress->text().trimmed() : direct ? network.publicIp :
            v6 ? addresses6->currentText() : route == Lan ? lanAddress->currentData().toString() : QString();
        const QHostAddress parsed(connectionAddress);
        if (parsed.protocol() != (v6 ? QAbstractSocket::IPv6Protocol : QAbstractSocket::IPv4Protocol) || parsed == QHostAddress::AnyIPv4 ||
            parsed == QHostAddress::Broadcast || parsed.isMulticast()) connectionAddress.clear();
        else connectionAddress = parsed.toString();
        const int localTcp = cfg("mslink-host.ini", "tcp_port", "14738").toInt();
        const int localUdp = cfg("mslink-host.ini", "udp_port", "14739").toInt();
        const bool localPortsValid = localTcp > 0 && localTcp <= 65535 && localUdp > 0 && localUdp <= 65535 && localTcp != localUdp;
        const auto syncPort = [this](QSpinBox *field, const QString &key, int port) {
            if (!QSettings().contains(settingsKey(key))) {
                const QSignalBlocker blocker(field);
                field->setValue(port);
            }
        };
        syncPort(publicTcp, "frp/tcp", localTcp);
        syncPort(publicUdp, "frp/udp", localUdp);
        syncPort(privateTcp, "frp/privateTcp", localTcp);
        syncPort(privateUdp, "frp/privateUdp", localUdp);
        const int targetTcp = custom ? privateTcp->value() : localTcp;
        const int targetUdp = custom ? privateUdp->value() : localUdp;
        connectionTcp = custom ? publicTcp->value() : localTcp;
        connectionUdp = custom ? publicUdp->value() : localUdp;
        const bool distinctTargets = targetTcp != targetUdp;
        const bool targetsMatch = targetTcp == localTcp && targetUdp == localUdp;
        const auto mappingIp = direct ? mappingAddress() : QString();
        const auto routeKey = directRouteKey(localTcp, localUdp, mappingIp);
        const bool canCheck = direct && !networkBusy && localPortsValid && !connectionAddress.isEmpty() && !mappingIp.isEmpty();
        const bool checked = direct && !mappingIp.isEmpty() && verifiedRoute == routeKey && verificationAge.isValid() && verificationAge.elapsed() <= 300000;
        const auto selected6=addresses6->currentText();
        const auto bound6=cfg("mslink-host.ini","bind6","off");
        const bool ready6=!selected6.isEmpty() && bound6==selected6 && listening6(selected6,localTcp,localUdp);
        enable6->setEnabled(!selected6.isEmpty() && !ready6 && !networkBusy && !actionHandle);
        disable6->setVisible(bound6!="off");
        disable6->setEnabled(!actionHandle && !networkBusy);
        status6->setText(ready6 ? "IPv6 已监听 · 等待主控端验证两端 TCP 与 UDP。"
            : selected6.isEmpty() ? "没有可用的公网 IPv6 地址。可选择局域网、IPv4 或 FRP。"
            : "公网 IPv6 候选 · 启用后分享邀请，由主控端实测。无需 IPv4 端口映射。");
        dualInvite->setVisible(direct && checked && ready6);
        frp6Invite->setVisible(frp && ready6 && NetworkProbe::publicIpv4(parsed));
        if (frp6Invite->isHidden()) frp6Invite->setChecked(false);
        pickV6->setVisible(!selected6.isEmpty() && !v6);
        pickV6->setText(ready6 ? "选用 IPv6" : "配置 IPv6");
        routeArtwork->setVisible(width() >= 900 && !direct && !networkBusy);
        templateMode->setEnabled(!networkBusy);
        manualRoute->setEnabled(!networkBusy);
        automaticMapping->setEnabled(!networkBusy && upnpLeaseKey.isEmpty());
        bestPath->setText(mappingBusy ? "正在申请临时端口映射" :
            networkBusy ? "正在检测可用线路…" :
            checked && ready6 ? "可以分享双栈邀请，主控端会为你选线" :
            checked ? "IPv4 外网校验已通过，可以分享邀请" :
            ready6 && v6 ? "IPv6 已监听，可分享邀请让主控端验证" :
            ready6 ? "建议试用 IPv6，无需配置 IPv4 端口映射" :
            v6 ? "可尝试 IPv6，先启用本机监听" :
            direct && !upnpLeaseKey.isEmpty() ? "临时映射已申请，请确认外网校验结果" :
            direct && pmpAvailable && !igdAvailable ? "路由器支持 NAT-PMP，可申请临时映射" :
            direct ? "尝试 UPnP 或手动转发下面两个端口" :
            "从这里开始");
        const bool endpointReady = (!v6 || ready6) && localPortsValid && targetsMatch && !connectionAddress.isEmpty() && (!direct || checked);
        for (auto *choice : automaticFields->findChildren<QPushButton*>()) choice->setEnabled(!networkBusy);
        detectAutomatic->setText(networkBusy ? "检测中…" : !network.localIp.isEmpty() ? "重新检测" : "自动检测网络");
        const auto emphasize = [](QPushButton *button,bool main) {
            const QString style = main ? "primary" : "";
            if (button->objectName()==style) return;
            button->setObjectName(style);
            button->style()->unpolish(button);
            button->style()->polish(button);
        };
        emphasize(detectAutomatic, !direct && !v6 && !endpointReady);
        emphasize(verifyDirect, direct && !checked && canCheck);
        emphasize(enable6, v6 && !ready6);
        detectAutomatic->setEnabled(!networkBusy);
        detectDirect->setEnabled(!networkBusy);
        detectDirect->setVisible(!automatic);
        verifyDirect->setEnabled(canCheck);
        const bool canMap = canCheck && mappingIp != connectionAddress && !checked && upnpLeaseKey.isEmpty();
        mapWithUpnp->setEnabled(canMap);
        mapWithUpnp->setVisible(upnpLeaseKey.isEmpty() && !checked && mappingIp != connectionAddress);
        mapWithPmp->setVisible(pmpAvailable && upnpLeaseKey.isEmpty() && !checked && mappingIp != connectionAddress);
        mapWithPmp->setEnabled(canMap && pmpAvailable);
        stopUpnpRenewal->setText(pmpLease ? "停止 NAT-PMP 续租" : "停止 UPnP 续租");
        stopUpnpRenewal->setVisible(!upnpLeaseKey.isEmpty());
        stopUpnpRenewal->setEnabled(!networkBusy);
        upnpStatus->setVisible(direct && !upnpStatus->text().isEmpty());
        if (direct) {
            auto instructions = QString("公网 IPv4 · %1\n").arg(connectionAddress.isEmpty() ? "待检测" : connectionAddress);
            if (checked) {
                instructions = QString("公网 IPv4 · %1    TCP %2    UDP %3").arg(connectionAddress).arg(localTcp).arg(localUdp);
            } else if (connectionAddress.isEmpty() || mappingIp.isEmpty() || !localPortsValid) {
                instructions += "请先完成直连网络检测，再配置端口映射。";
            } else if (mappingIp == connectionAddress) {
                instructions += QString("本机拥有此公网 IPv4。请放行 TCP %1、UDP %2。\n").arg(localTcp).arg(localUdp);
            } else {
                instructions += QString("手动转发到本机 %2    TCP %1    UDP %3")
                    .arg(localTcp).arg(mappingIp).arg(localUdp);
            }
            directMapping->setText(instructions.trimmed());
        }
        stepHint->setVisible(route != Undetected);
        stepHint->setText(frp ? "使用自己的 FRP 服务，将两条代理加入现有 frpc 配置。"
            : v6 ? "主控端需升级到 2.3.5。路由器须允许对应 IPv6 入站流量，媒体流未加密。"
            : direct ? "只开放上述 mslink 端口。公网直连沿用现有串流协议，媒体流未加密。"
                     : "主控端和本机使用同一个网络时，分享此地址。");
        mappingStatus->setText(!distinctTargets ? "MiniStream 的 TCP 和 UDP 内网监听端口必须不同。"
            : !targetsMatch ? QString("当前主机监听配置为 TCP %1 / UDP %2。请应用内网端口后再生成邀请。").arg(localTcp).arg(localUdp)
            : QString());
        mappingStatus->setVisible(!distinctTargets || !targetsMatch);
        applyMapping->setVisible(custom && distinctTargets && !targetsMatch);
        if (direct) {
            if (checked) routeStatus->setText("公网直连已就绪 · TCP、UDP 均通过外网校验。");
            else if (!verifiedRoute.isEmpty()) routeStatus->setText("外网校验已过期或配置已变更，请重新校验端口。");
            else if (!portCheckResult.isEmpty()) routeStatus->setText(portCheckResult);
            else routeStatus->setText("映射完成后校验 TCP 和 UDP，通过后即可生成邀请。");
        } else if (v6) {
            routeStatus->setText(ready6 ? "可生成 IPv6 待验证邀请。双端实测通过后才能连接。" : "请先检测并启用本机 IPv6 监听。");
        } else if (route == Undetected) {
            routeStatus->setText("选好线路后，可在这里生成邀请链接。");
        } else {
            routeStatus->setText(endpointReady ? frp ? "请在主控端测试公网 TCP 和 UDP。" : "局域网地址已就绪。"
                : connectionAddress.isEmpty() ? "请先确认连接地址。" : "请先核对本机隧道端口。");
        }
        summary->setVisible(route != Undetected && !direct);
        copyConnection->setVisible(route != Undetected);
        summary->setText(QString("%1  ·  TCP %2  ·  UDP %3")
            .arg(connectionAddress.isEmpty() ? "待配置" : connectionAddress)
            .arg(connectionTcp).arg(connectionUdp));
        copyEndpoint->setEnabled(!connectionAddress.isEmpty());
        copyConnection->setEnabled(endpointReady && !networkBusy);
        mappingFields->setVisible(custom);
        frpCopy->setVisible(frp);
        const auto bind = cfg("mslink-host.ini", "bind", "0.0.0.0");
        const auto localAddress = bind == "0.0.0.0" ? QString("127.0.0.1") : bind;
        const bool localAddressValid = QHostAddress(localAddress).protocol() == QAbstractSocket::IPv4Protocol;
        frpCopy->setEnabled(frp && localAddressValid && distinctTargets &&
                            targetTcp > 0 && targetTcp <= 65535 && targetUdp > 0 && targetUdp <= 65535);
        frpTemplate = !frpCopy->isEnabled() ? QString() :
            QString("[[proxies]]\nname = \"ministream-tcp\"\ntype = \"tcp\"\nlocalIP = \"%1\"\n"
                    "localPort = %2\nremotePort = %3\n\n"
                    "[[proxies]]\nname = \"ministream-udp\"\ntype = \"udp\"\nlocalIP = \"%1\"\n"
                    "localPort = %4\nremotePort = %5\n")
                .arg(localAddress).arg(targetTcp).arg(connectionTcp).arg(targetUdp).arg(connectionUdp);
    }

    void shareInvitation()
    {
        refreshSetup();
        if (!copyConnection->isEnabled()) return;
        const auto password = cfg("mslink-host.ini", "password", "");
        const auto route = selectedRoute();
        const bool frpDual = route == Frp && !frp6Invite->isHidden() && frp6Invite->isChecked();
        if (!HostSetup::validPassword(password, (frpDual || route == PublicIpv4 || route == PublicIpv6) ? 12 : 1)) {
            setupNotice->setText((frpDual || route == PublicIpv4 || route == PublicIpv6) ? "生成公网邀请前，请设置至少 12 位的独立隧道口令。" : "请先设置有效的隧道口令。");
            return;
        }
        const auto ip = connectionAddress;
        const int tcpPort = connectionTcp, udpPort = connectionUdp;
        // Keep v1's cross-network transport value so existing browsers and clients can open the invitation.
        QJsonObject invite{{"v",1},{"mode",route == Lan ? "lan" : "frp"},{"ip",ip},{"tcp",tcpPort},{"udp",udpPort},{"key",password}};
        if (route == PublicIpv4 || frpDual) invite.insert("probe",1);
        if (frpDual) {
            // The FRP public ports can differ from those on the local IPv6 listener.
            invite.insert("alt6",QJsonObject{{"ip",addresses6->currentText()},
                {"tcp",cfg("mslink-host.ini","tcp_port","14738").toInt()},
                {"udp",cfg("mslink-host.ini","udp_port","14739").toInt()}});
        }
        if (route == PublicIpv6) invite.insert("route","public-ipv6");
        if (route == PublicIpv4) {
            invite.insert("route", "public-ipv4");
            if (dualInvite->isChecked() && !dualInvite->isHidden())
                invite.insert("ip6",addresses6->currentText());
        }
        const auto approval = cfg("mslink-host.ini", "target", "127.0.0.1") == "127.0.0.1"
            ? pairing.issue(root) : QJsonObject();
        for (auto item = approval.begin(); item != approval.end(); ++item) invite.insert(item.key(), item.value());
        const auto payload = QJsonDocument(invite).toJson(QJsonDocument::Compact).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        copyText("https://ministream.jianhx.com/connect.html#" + QString::fromLatin1(payload), true, QStringLiteral("邀请链接"));
        if (clipboardSequence) setupNotice->setText(approval.isEmpty()
            ? "邀请已复制。首次配对时需要在 Sunshine 输入 PIN。"
            : "邀请已复制。自动配对授权 10 分钟内可使用一次，请保持控制台在托盘运行。");
    }

    void copyTunnelPassword()
    {
        const auto password = cfg("mslink-host.ini", "password", "");
        if (!HostSetup::validPassword(password, 1)) {
            setupNotice->setText("无法读取有效口令。请确认是完整安装目录，或点击「更换隧道口令」。");
            return;
        }
        copyText(password, true, QStringLiteral("隧道口令"));
    }

    QWidget *setupPage()
    {
        auto *page = makePage({});
        page->setObjectName("connectionPage");
        auto *card = new QFrame;
        card->setObjectName("connectionPanel");
        auto *form = new QVBoxLayout(card);
        form->setContentsMargins(22, 19, 22, 19);
        form->setSpacing(10);
        templateMode = new QTabBar;
        templateMode->setObjectName("connectionTabs");
        templateMode->setExpanding(false);
        templateMode->setDrawBase(false);
        templateMode->addTab("自动检测");
        templateMode->addTab("手动选择");
        templateMode->setAccessibleName("连接方式设置");
        qobject_cast<QVBoxLayout *>(page->layout())->addWidget(templateMode, 0, Qt::AlignLeft);

        automaticFields = new QWidget;
        automaticFields->setObjectName("connectionFields");
        auto *automaticForm = new QVBoxLayout(automaticFields);
        automaticForm->setContentsMargins(0, 0, 0, 0);
        auto *welcome = new QHBoxLayout;
        auto *introduction = new QVBoxLayout;
        bestPath = Ui::text("", "routeTitle");
        bestPath->setWordWrap(true);
        introduction->addStretch();
        introduction->addWidget(bestPath);
        automaticResult = Ui::text("两台电脑在同一网络时，直接使用局域网。\n跨网连接时，先检测 IPv4、IPv6 和路由器支持的映射方式。", "connectionHelp");
        automaticResult->setWordWrap(true);
        introduction->addWidget(automaticResult);
        introduction->addStretch();
        introduction->setSpacing(8);
        welcome->addLayout(introduction, 1);
        routeArtwork = Ui::text("");
        routeArtwork->setPixmap(QPixmap(":/stream.png").scaledToWidth(360,Qt::SmoothTransformation));
        auto scene = routeArtwork->pixmap();
        scene.setDevicePixelRatio(2);
        routeArtwork->setPixmap(scene);
        routeArtwork->setAccessibleName("同一画面串流到另一台电脑");
        welcome->addWidget(routeArtwork);
        automaticForm->addLayout(welcome);
        automaticForm->setSpacing(12);
        automaticMapping = new QCheckBox("外网校验未通过时，自动尝试 UPnP 或 NAT-PMP 临时映射");
        automaticMapping->setToolTip("仅勾选后生效。优先 UPnP，未发现 UPnP 且网关支持 NAT-PMP 时使用后者。媒体流未加密，请只向可信设备分享。");
        automaticForm->addWidget(automaticMapping);
        auto *automaticActions = new QHBoxLayout;
        detectAutomatic = button("自动检测网络", [this] { detectNetwork(true); }, "primary");
        automaticActions->addWidget(detectAutomatic);
        automaticActions->addWidget(button("使用局域网", [this] { selectManualRoute(Lan); }));
        pickV6 = button("配置 IPv6", [this] { selectManualRoute(PublicIpv6); });
        automaticActions->addWidget(pickV6);
        automaticActions->addWidget(button("配置 FRP", [this] { selectManualRoute(Frp); }));
        automaticActions->addStretch();
        automaticForm->addLayout(automaticActions);
        form->addWidget(automaticFields);

        manualRoute = new QComboBox;
        manualRoute->setAccessibleName("手动连接方式");
        manualRoute->addItem("局域网直连", int(Lan));
        manualRoute->addItem("公网 IPv4 直连", int(PublicIpv4));
        manualRoute->addItem("FRP 穿透", int(Frp));
        manualRoute->addItem("公网 IPv6 直连",int(PublicIpv6));
        const int rememberedRoute = manualRoute->findData(QSettings().value(settingsKey("connection/manualRoute"), int(Lan)));
        manualRoute->setCurrentIndex(qMax(rememberedRoute, 0));
        form->addWidget(manualRoute);

        auto *lan = new QWidget;
        lanFields = lan;
        lan->setObjectName("connectionFields");
        auto *lanForm = new QFormLayout(lan);
        lanForm->setContentsMargins(0, 0, 0, 0);
        lanAddress = new QComboBox;
        lanAddress->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        lanAddress->setAccessibleName("本机网卡地址");
        HostSetup::populateLanAddresses(lanAddress, cfg("mslink-host.ini", "bind", "0.0.0.0"));
        const auto lanIndex = lanAddress->findData(QSettings().value(settingsKey("lan")));
        if (lanIndex >= 0) lanAddress->setCurrentIndex(lanIndex);
        auto *lanRow = new QHBoxLayout;
        lanRow->addWidget(lanAddress, 1);
        lanRow->addWidget(button("刷新网卡", [this] { HostSetup::populateLanAddresses(lanAddress, cfg("mslink-host.ini", "bind", "0.0.0.0")); refreshSetup(); }));
        lanForm->addRow("本机 IPv4", lanRow);
        form->addWidget(lan);

        directFields = new QWidget;
        directFields->setObjectName("connectionFields");
        auto *directForm = new QVBoxLayout(directFields);
        directForm->setContentsMargins(0, 0, 0, 0);
        directMapping = Ui::text("", "connectionLabel");
        directMapping->setWordWrap(true);
        directMapping->setTextInteractionFlags(Qt::TextSelectableByMouse);
        directForm->addWidget(directMapping);
        auto *directActions = new QHBoxLayout;
        detectDirect = button("检测公网 IPv4", [this] { detectNetwork(false); });
        verifyDirect = button("校验端口映射", [this] { checkPublicPorts(); }, "primary");
        mapWithUpnp = button("用 UPnP 自动映射", [this] { requestMapping(); });
        mapWithPmp = button("用 NAT-PMP 映射", [this] { requestMapping(false, true); });
        mapWithPmp->setToolTip("向支持 NAT-PMP 的网关申请 5 分钟临时映射，再从外网校验。");
        stopUpnpRenewal = button("停止 UPnP 续租", [this] {
            upnpRenewal.stop();
            upnpLeaseKey.clear();
            verifiedRoute.clear();
            portCheckResult.clear();
            upnpStatus->setText("已停止续租，路由器映射将在租约结束后到期。");
            refreshSetup();
        });
        directActions->addWidget(detectDirect);
        directActions->addWidget(verifyDirect);
        directActions->addWidget(mapWithUpnp);
        directActions->addWidget(mapWithPmp);
        directActions->addWidget(stopUpnpRenewal);
        directActions->addStretch();
        directForm->addLayout(directActions);
        upnpStatus = Ui::text("", "connectionHelp");
        upnpStatus->setWordWrap(true);
        directForm->addWidget(upnpStatus);
        upnpRenewal.setSingleShot(true);
        connect(&upnpRenewal, &QTimer::timeout, this, [this] { requestMapping(true); });
        dualInvite = new QCheckBox("邀请中同时提供 IPv6，允许主控端选择线路");
        dualInvite->setChecked(true);
        directForm->addWidget(dualInvite);
        form->addWidget(directFields);

        v6Fields = new QWidget;
        auto *v6Form = new QVBoxLayout(v6Fields);
        v6Form->setContentsMargins(0,0,0,0);
        status6 = Ui::text("", "connectionHelp");
        status6->setWordWrap(true);
        v6Form->addWidget(status6);
        addresses6 = new QComboBox;
        addresses6->setAccessibleName("本机公网 IPv6 地址");
        reloadV6();
        v6Form->addWidget(addresses6);
        auto *actions6 = new QHBoxLayout;
        enable6 = button("启用 IPv6 监听",[this]{ action("ipv6","tunnel",addresses6->currentText()); });
        disable6 = button("关闭 IPv6 监听",[this]{ action("ipv6","tunnel"); });
        actions6->addWidget(button("重新检测 IPv6",[this]{ reloadV6();refreshSetup(); }));
        actions6->addWidget(enable6);
        actions6->addWidget(disable6);
        actions6->addStretch();
        v6Form->addLayout(actions6);
        form->addWidget(v6Fields);
        connect(addresses6,&QComboBox::currentIndexChanged,this,[this]{refreshSetup();});
        auto *frp = new QWidget;
        frpFields = frp;
        frp->setObjectName("connectionFields");
        auto *frpForm = new QVBoxLayout(frp);
        frpForm->setContentsMargins(0, 0, 0, 0);
        frpForm->setSpacing(10);
        auto *addressLabel = Ui::text("公网 IPv4", "connectionLabel");
        publicAddress = new QLineEdit(QSettings().value(settingsKey("frp/address")).toString());
        publicAddress->setPlaceholderText("输入穿透后的公网 IPv4");
        publicAddress->setObjectName("publicAddress");
        publicAddress->setMaxLength(15);
        publicAddress->setAccessibleName(addressLabel->text());
        addressLabel->setBuddy(publicAddress);
        frpForm->addWidget(addressLabel);
        frpForm->addWidget(publicAddress);
        advancedMapping = new QCheckBox("自定义公网与内网端口映射");
        const QSettings settings;
        const bool hasOldMapping = settings.contains(settingsKey("frp/tcp")) || settings.contains(settingsKey("frp/udp"));
        advancedMapping->setChecked(settings.value(settingsKey("frp/customMapping"), hasOldMapping).toBool());
        frpForm->addWidget(advancedMapping);
        connect(advancedMapping, &QCheckBox::toggled, this, [this](bool enabled) {
            QSettings().setValue(settingsKey("frp/customMapping"), enabled);
            refreshSetup();
        });

        auto *mappingCard = new QWidget;
        mappingCard->setObjectName("mappingTable");
        mappingFields = mappingCard;
        auto *mapping = new QGridLayout(mappingCard);
        mapping->setContentsMargins(12, 8, 12, 9);
        mapping->setHorizontalSpacing(10);
        mapping->setVerticalSpacing(6);
        mapping->setColumnStretch(1, 1);
        mapping->setColumnStretch(3, 1);
        mapping->addWidget(Ui::text("公网端口", "muted"), 1, 1);
        mapping->addWidget(Ui::text("本机隧道端口", "muted"), 1, 3);
        auto port = [this, mapping](const QString &name, const QString &key, int row, int column) {
            auto *field = new QSpinBox;
            field->setObjectName("mappingPort");
            field->setAccessibleName(name);
            field->setRange(1, 65535);
            field->setValue(QSettings().value(settingsKey(key), 1).toInt());
            field->setKeyboardTracking(false);
            field->setButtonSymbols(QAbstractSpinBox::NoButtons);
            connect(field, &QSpinBox::valueChanged, this, [this, key](int value) {
                QSettings().setValue(settingsKey(key), value);
                refreshSetup();
            });
            mapping->addWidget(field, row, column);
            return field;
        };
        mapping->addWidget(Ui::text("TCP", "sectionTitle"), 2, 0);
        mapping->addWidget(Ui::text("→", "muted"), 2, 2);
        mapping->addWidget(Ui::text("UDP", "sectionTitle"), 3, 0);
        mapping->addWidget(Ui::text("→", "muted"), 3, 2);
        publicTcp = port("公网 TCP 端口", "frp/tcp", 2, 1);
        privateTcp = port("内网 TCP 端口", "frp/privateTcp", 2, 3);
        publicUdp = port("公网 UDP 端口", "frp/udp", 3, 1);
        privateUdp = port("内网 UDP 端口", "frp/privateUdp", 3, 3);
        mappingStatus = Ui::text("", "muted");
        mappingStatus->setWordWrap(true);
        mapping->addWidget(mappingStatus, 4, 0, 1, 4);
        applyMapping = button("在服务设置中应用内网端口", [this] {
            advancedConfig->setChecked(true);
            tcp->setValue(privateTcp->value());
            udp->setValue(privateUdp->value());
            serviceNav->click();
            save->setFocus();
        });
        mapping->addWidget(applyMapping, 5, 0, 1, 4, Qt::AlignLeft);

        form->addWidget(frp);
        frp6Invite = new QCheckBox("同时分享本机公网 IPv6，主控端可在 IPv6 和 FRP 间选线");
        frp6Invite->setToolTip("会把本机 IPv6 地址和监听端口写入邀请。仅向可信设备分享，媒体流未加密。");
        form->addWidget(frp6Invite);
        stepHint = Ui::text("", "muted");
        stepHint->setWordWrap(true);
        form->addWidget(stepHint);
        form->addWidget(mappingCard);
        card->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
        page->layout()->addWidget(card);

        setupFooter = new QFrame;
        setupFooter->setObjectName("connectionFooter");
        auto *details = new QVBoxLayout(setupFooter);
        details->setContentsMargins(16, 10, 16, 10);
        details->setSpacing(5);
        auto *copyRow = new QHBoxLayout;
        copyRow->setSpacing(8);
        routeStatus = Ui::text("", "connectionHelp");
        routeStatus->setWordWrap(true);
        summary = Ui::text("", "connectionSummary");
        summary->setTextFormat(Qt::PlainText);
        summary->setWordWrap(true);
        details->addWidget(summary);
        copyConnection = button("生成并复制邀请链接", [this] { shareInvitation(); }, "inviteAction");
        copyRow->addWidget(routeStatus, 1);
        frpCopy = button("复制 frpc 代理段", [this] {
            copyText(frpTemplate, false, QStringLiteral("FRP 配置"));
            setupNotice->setText("已复制 TCP 和 UDP 代理段。请合并到现有 frpc 配置。");
        });
        copyRow->addWidget(frpCopy);
        auto *credentials = new QToolButton;
        credentials->setText("更多");
        credentials->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(credentials);
        copyEndpoint = menu->addAction("复制地址", this, [this] { copyText(connectionAddress, false, QStringLiteral("连接地址")); });
        menu->addAction("复制隧道口令", this, [this] { copyTunnelPassword(); });
        menu->addAction("更换隧道口令", this, [this] { action("password", "tunnel"); });
        credentials->setMenu(menu);
        copyRow->addWidget(credentials);
        copyRow->addWidget(copyConnection);
        setupNotice = Ui::text("", "connectionHelp");
        setupNotice->setWordWrap(true);
        details->addLayout(copyRow);
        details->addWidget(setupNotice);
        page->layout()->addWidget(setupFooter);
        page->layout()->addWidget(hero("正在检查主机", "状态会自动刷新"));
        page->layout()->addWidget(connectedDevices());
        qobject_cast<QVBoxLayout *>(page->layout())->addStretch();
        connect(templateMode, &QTabBar::currentChanged, this, [this](int index) {
            QSettings().setValue(settingsKey("connection/manual"), index == 1);
            setupNotice->clear();
            refreshSetup();
        });
        connect(manualRoute, &QComboBox::currentIndexChanged, this, [this] {
            QSettings().setValue(settingsKey("connection/manualRoute"), manualRoute->currentData());
            setupNotice->clear();
            refreshSetup();
        });
        connect(lanAddress, &QComboBox::currentIndexChanged, this, [this] {
            const auto value = lanAddress->currentData();
            if (value.isValid()) QSettings().setValue(settingsKey("lan"), value);
            refreshSetup();
        });
        connect(publicAddress, &QLineEdit::textChanged, this, [this] { refreshSetup(); });
        connect(publicAddress, &QLineEdit::editingFinished, this, [this] {
            QSettings().setValue(settingsKey("frp/address"), publicAddress->text().trimmed());
        });
        templateMode->setCurrentIndex(QSettings().value(settingsKey("connection/manual"), false).toBool() ? 1 : 0);
        refreshSetup();
        return page;
    }

    void runSelfCheck()
    {
        if (selfCheck.state() != QProcess::NotRunning) return;
        checkButton->setEnabled(false);
        checkResult->setText("正在检查 Sunshine、隧道端口与 Windows 防火墙…");
        checkDeadline.start(22000);
        selfCheck.start(HostSetup::powerShell(), {"-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
            root + "/_internal/host-health.ps1", "-Root", root});
    }

    void showCheckResults(const QJsonObject &result)
    {
        if (result.isEmpty()) {
            checkResult->setText("未取得自检结果。请确认安装完整，或稍后重试。");
            return;
        }
        const auto listener = [](const QString &value) -> QString {
            if (value == "ready") return "通过 · 本安装目录的进程已监听";
            if (value == "limited") return "已监听 · 核对了进程，Windows 限制路径核验";
            if (value == "missing") return "待处理 · 未监听，可尝试启动对应服务";
            if (value == "occupied") return "待处理 · 端口被其他程序占用";
            return "无法核验 · 请检查权限与进程";
        };
        const auto rule = [](const QString &value) -> QString {
            if (value == "ready") return "通过 · 已找到匹配的启用入站规则";
            if (value == "missing") return "待处理 · 未匹配 MiniStream 规则，可点「修复防火墙规则」";
            return "无法核验 · 请检查 Windows 防火墙服务与权限";
        };
        const auto v = [&](const char *key) { return result.value(key).toString(); };
        QStringList lines;
        if (v("config") != "ready") lines << "隧道配置 · 无法读取有效的端口或口令，请核对安装与连接设置。";
        lines << "Sunshine 47989 · " + listener(v("sunshine"));
        if (v("sunshine") == "ready" || v("sunshine") == "limited") lines << QString("Sunshine 本地响应 · ") +
            (v("http") == "ready" ? "通过 · 服务已回应" : "待处理 · 未收到有效 serverinfo，请查看 Sunshine 日志");
        if (v("config") == "ready") {
            lines << QString("隧道 TCP %1 · %2").arg(result.value("tcpPort").toInt()).arg(listener(v("tcp")));
            lines << QString("隧道 UDP %1 · %2").arg(result.value("udpPort").toInt()).arg(listener(v("udp")));
            lines << "防火墙 TCP · " + rule(v("firewallTcp"));
            lines << "防火墙 UDP · " + rule(v("firewallUdp"));
        }
        const auto policy = v("policy");
        lines << QString("防火墙活动配置 · ") + (policy == "ready" ? "已启用并允许入站规则"
            : policy == "disabled" ? "至少一个活动配置已关闭"
            : policy == "restricted" ? "系统策略可能阻止本地入站规则" : "无法核验");
        const auto startup = v("startup");
        lines << QString("登录自启 · ") + (startup == "ready" ? "两项后台任务已启用"
            : startup == "missing" ? "任务缺失、已禁用或指向其他目录" : "无法核验");
        lines << "验证外网 TCP 和 UDP 回程：请用另一台电脑的连接向导测试。";
        checkResult->setText(lines.join('\n'));
    }

    QWidget *servicePage() {
        auto *page = makePage("先运行自检，再按结果启动服务、修复防火墙或查看日志。");
        auto *check = Ui::card();
        auto *checkLayout = new QVBoxLayout(check);
        checkLayout->setContentsMargins(20, 16, 20, 16);
        auto *checkActions = new QHBoxLayout;
        checkButton = button("运行自检", [this] { runSelfCheck(); }, "primary");
        checkActions->addWidget(checkButton);
        checkActions->addWidget(button("修复防火墙规则", [this] { action("firewall", "tunnel"); }));
        checkActions->addStretch();
        checkLayout->addLayout(checkActions);
        checkResult = Ui::text("点击「运行自检」，核对 Sunshine 响应、TCP/UDP 监听、防火墙规则及登录自启任务。", "muted");
        checkResult->setWordWrap(true);
        checkLayout->addWidget(checkResult);
        page->layout()->addWidget(check);
        auto *services = Ui::card();
        auto *layout = new QVBoxLayout(services);
        layout->setContentsMargins(22, 18, 22, 18);
        layout->addWidget(Ui::text("服务与运行环境", "sectionTitle"));
        serviceState = Ui::text("正在检查本机服务…", "muted");
        runtimeState = Ui::text("", "muted");
        layout->addWidget(serviceState);
        layout->addWidget(runtimeState);
        for (auto pair : QList<QPair<QString, QString>>{{"Sunshine · 画面与输入", "sunshine"}, {"mslink · 连接隧道", "tunnel"}}) {
            auto *row = new QHBoxLayout;
            row->addWidget(Ui::text(pair.first), 1);
            row->addWidget(button("启动", [this, pair] { action("start", pair.second); }));
            row->addWidget(button("重新启动", [this, pair] { action("restart", pair.second); }));
            row->addWidget(button("停止", [this, pair] { action("stop", pair.second); }, "danger"));
            layout->addLayout(row);
        }
        page->layout()->addWidget(services);
        auto *config = Ui::card();
        advancedConfig = new QToolButton;
        advancedConfig->setText("监听端口与超时");
        advancedConfig->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        advancedConfig->setArrowType(Qt::RightArrow);
        advancedConfig->setCheckable(true);
        connect(advancedConfig, &QToolButton::toggled, config, &QWidget::setVisible);
        connect(advancedConfig, &QToolButton::toggled, this, [this](bool open) {
            advancedConfig->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
        });
        page->layout()->addWidget(advancedConfig);
        auto *form = new QFormLayout(config);
        form->setContentsMargins(22, 18, 22, 18);
        form->setVerticalSpacing(14);
        form->addRow(Ui::text("基础连接设置", "sectionTitle"));
        tcp = new QSpinBox; tcp->setRange(1, 65535); tcp->setValue(cfg("mslink-host.ini", "tcp_port", "14738").toInt());
        udp = new QSpinBox; udp->setRange(1, 65535); udp->setValue(cfg("mslink-host.ini", "udp_port", "14739").toInt());
        timeout = new QSpinBox; timeout->setRange(1000, 120000); timeout->setSingleStep(1000); timeout->setSuffix(" ms"); timeout->setValue(cfg("sunshine/config/sunshine.conf", "ping_timeout", "10000").toInt());
        form->addRow("隧道 TCP 端口", tcp);
        form->addRow("隧道 UDP 端口", udp);
        form->addRow("Sunshine 连接超时", timeout);
        save = button("保存配置", [this] { action("save", "all"); }, "primary");
        form->addRow(save);
        auto *hint = Ui::text("保存后请重启相关服务以应用设置。改端口后，请修复防火墙规则并更新主控端及 FRP 映射。", "muted");
        hint->setWordWrap(true);
        form->addRow(hint);
        page->layout()->addWidget(config);
        config->hide();
        auto *diagnostics = Ui::card();
        auto *logLayout = new QVBoxLayout(diagnostics);
        logLayout->setContentsMargins(20, 15, 20, 15);
        logLayout->addWidget(Ui::text("日志与导出", "sectionTitle"));
        auto *row = new QHBoxLayout;
        logKind = new QComboBox;
        logKind->addItem("管理操作", "gui-action.log");
        logKind->addItem("隧道采样历史", "mslink-status.jsonl");
        logKind->addItem("Sunshine 启动", "run-sunshine.log");
        logKind->addItem("隧道启动错误", "run-tunnel-error.log");
        logKind->addItem("Sunshine 日志", "sunshine/config/sunshine.log");
        row->addWidget(logKind, 1);
        row->addWidget(button("导出诊断", [this] { exportReport(); }));
        logLayout->addLayout(row);
        logs = new QPlainTextEdit;
        logs->setReadOnly(true);
        logs->setMinimumHeight(200);
        logLayout->addWidget(logs);
        page->layout()->addWidget(diagnostics);
        qobject_cast<QVBoxLayout *>(page->layout())->addStretch();
        return page;
    }

    void populateEvents() {
        if (!eventsTable || !eventLevel) return;
        const auto events = current.value("events").toArray();
        QList<QJsonObject> filtered;
        for (const auto &value : events) {
            const auto event = value.toObject();
            const bool warning = event.value("level").toString() != "info";
            if (eventLevel->currentIndex() == 0 || (eventLevel->currentIndex() == 1 ? true : warning)) filtered.append(event);
        }
        eventsTable->setRowCount(qMin(30, filtered.size()));
        for (int row = 0; row < eventsTable->rowCount(); ++row) {
            const auto event = filtered.at(filtered.size() - 1 - row);
            const auto time = QDateTime::fromMSecsSinceEpoch(qint64(event.value("time_unix_ms").toDouble())).toString("HH:mm:ss");
            const bool warning = event.value("level").toString() != "info";
            const QStringList values{time, warning ? "注意" : "信息", event.value("message").toString()};
            for (int column = 0; column < 3; ++column) {
                auto *item = new QTableWidgetItem(values[column]);
                if (warning) item->setForeground(Ui::Warning);
                eventsTable->setItem(row, column, item);
            }
        }
    }

    void refresh() {
        const auto tcpPort = cfg("mslink-host.ini", "tcp_port", "14738").toInt();
        const bool sun = listening(47989, "sunshine/sunshine.exe");
        const bool tun = listening(tcpPort, "mslink.exe");
        serviceState->setText(QString("Sunshine HTTP：%1    /    mslink TCP：%2").arg(sun ? "已监听" : "未验证", tun ? "已监听" : "未验证"));
        runtimeState->setText(QFile::exists(QCoreApplication::applicationDirPath() + "/msvcp140.dll")
            ? "运行环境：已随程序部署匹配的 VC143 x64 运行库" : "运行环境：使用系统 VC++ 运行库，请确认已安装配套版本");
        QJsonObject state;
        QFile file(root + "/mslink-status.json");
        if (file.size() < 65536 && file.open(QIODevice::ReadOnly)) state = QJsonDocument::fromJson(file.readAll()).object();
        const auto stamp = state.value("updated_unix_ms").toDouble();
        const auto age = QDateTime::currentMSecsSinceEpoch() - stamp;
        const bool fresh = state.value("schema").toInt() == 1 && state.value("role").toString() == "host" && age >= 0 && age < 5000 && processMatches(qint64(state.value("pid").toDouble()));
        const bool up = fresh && state.value("tunnel_up").toBool();
        current = fresh ? state : QJsonObject();
        bool addressesChanged = false;
        if (addresses6 && isVisible() && !networkBusy && addressRefresh.elapsed() >= 15000 && !addresses6->view()->isVisible()) {
            addressRefresh.restart();
            const auto candidates = NetworkProbe::ipv6Candidates();
            QStringList shown;
            for (int i=0; i<addresses6->count(); ++i) shown.append(addresses6->itemText(i));
            if (shown != candidates) {
                const auto previous = addresses6->currentText();
                reloadV6();
                const QSignalBlocker block(addresses6);
                if (addresses6->findText(previous)>=0) addresses6->setCurrentText(previous);
                addressesChanged = true;
            }
        }
        if (addresses6 && (addressesChanged || selectedRoute()==PublicIpv6 || cfg("mslink-host.ini","bind6","off")!="off"))
            refreshSetup();
        QJsonObject peer;
        if (up && state.value("peer_report_age_ms").toDouble(1e20) < 5000) peer = QJsonDocument::fromJson(state.value("peer_report_json").toString().toUtf8()).object();
        QJsonObject media;
        if (peer.value("media_age_ms").toDouble(1e20) < 5000) media = peer.value("media").toObject();
        const bool hasMedia = up && media.value("received_fps").toDouble() > 0;
        const auto absent = QJsonValue(QJsonValue::Null);
        if (!previousHistoryMs && fresh) {
            QFile historyFile(root + "/mslink-status.jsonl");
            if (historyFile.open(QIODevice::ReadOnly)) {
                const auto lines = historyFile.readAll().split('\n');
                const int first = qMax(0, lines.size() - 300);
                qint64 previousStamp = 0;
                double previousDown = 0, previousUp = 0;
                qint64 previousPid = -1;
                for (int i = first; i < lines.size(); ++i) {
                    const auto sample = QJsonDocument::fromJson(lines[i].trimmed()).object();
                    const auto sampleStamp = qint64(sample.value("updated_unix_ms").toDouble());
                    if (sampleStamp <= 0) continue;
                    const double down = sample.value("tcp_bytes_down").toDouble() + sample.value("udp_bytes_down").toDouble();
                    const double upBytes = sample.value("tcp_bytes_up").toDouble() + sample.value("udp_bytes_up").toDouble();
                    const double dt = double(sampleStamp - previousStamp) / 1000;
                    const bool canDiff = previousPid == qint64(sample.value("pid").toDouble()) && dt > 0 && dt < 5 && down >= previousDown && upBytes >= previousUp && sample.value("tunnel_up").toBool();
                    sendTrend->append(sampleStamp, canDiff ? (down - previousDown) * 8 / dt / 1e6 : std::numeric_limits<double>::quiet_NaN());
                    receiveTrend->append(sampleStamp, canDiff ? (upBytes - previousUp) * 8 / dt / 1e6 : std::numeric_limits<double>::quiet_NaN());
                    rttTrend->append(sampleStamp, sample.value("tunnel_up").toBool() ? sample.value("rtt_ms").toDouble(std::numeric_limits<double>::quiet_NaN()) : std::numeric_limits<double>::quiet_NaN());
                    queueTrend->append(sampleStamp, sample.value("queued_bytes").toDouble() / 1024);
                    previousStamp = sampleStamp;
                    previousDown = down;
                    previousUp = upBytes;
                    previousPid = qint64(sample.value("pid").toDouble());
                }
                previousHistoryMs = previousStamp;
            }
        }
        if (fresh && stamp > previousHistoryMs) {
            sendMbps = receiveMbps = std::numeric_limits<double>::quiet_NaN();
            const double dt = (stamp - previous.value("updated_unix_ms").toDouble()) / 1000;
            const double down = state.value("tcp_bytes_down").toDouble() + state.value("udp_bytes_down").toDouble();
            const double oldDown = previous.value("tcp_bytes_down").toDouble() + previous.value("udp_bytes_down").toDouble();
            const double sentUp = state.value("tcp_bytes_up").toDouble() + state.value("udp_bytes_up").toDouble();
            const double oldUp = previous.value("tcp_bytes_up").toDouble() + previous.value("udp_bytes_up").toDouble();
            if (previous.value("pid") == state.value("pid") && dt > 0 && dt < 5 && down >= oldDown && sentUp >= oldUp && up) {
                sendMbps = (down - oldDown) * 8 / dt / 1e6;
                receiveMbps = (sentUp - oldUp) * 8 / dt / 1e6;
            }
            if (stamp > previousHistoryMs) {
                sendTrend->append(stamp, sendMbps);
                receiveTrend->append(stamp, receiveMbps);
                rttTrend->append(stamp, up ? state.value("rtt_ms").toDouble(std::numeric_limits<double>::quiet_NaN()) : std::numeric_limits<double>::quiet_NaN());
                queueTrend->append(stamp, state.value("queued_bytes").toDouble() / 1024);
                previousHistoryMs = qint64(stamp);
            }
            previous = state;
        } else if (!fresh) {
            previous = {};
            sendMbps = receiveMbps = std::numeric_limits<double>::quiet_NaN();
        }
        rtt->set(number(up ? state.value("rtt_ms") : absent, 0, " ms"), up ? "心跳抖动 " + number(state.value("rtt_jitter_ms"), 0, " ms") : "TCP 心跳 RTT · 非端到端操作延迟");
        fps->set(number(hasMedia ? media.value("fps") : absent, 1, " FPS"));
        traffic->set(std::isfinite(sendMbps) ? QString::number(sendMbps, 'f', 2) + " Mbps" : "—");
        drop->set(number(hasMedia ? media.value("network_frame_drop_percent") : absent, 2, " %"));
        decode->set(number(hasMedia ? media.value("decode_ms") : absent, 2, " ms"));
        queue->set(number(hasMedia ? media.value("queue_ms") : absent, 2, " ms"));
        jitter->set(number(up ? state.value("rtt_jitter_ms") : absent, 0, " ms"));
        tcpFlows->set(up ? QString::number(state.value("active_tcp_streams").toInt()) : "—");
        udpFlows->set(up ? QString::number(state.value("active_udp_flows").toInt()) : "—");
        queued->set(up ? Ui::bytes(qint64(state.value("queued_bytes").toDouble())) : "—", up ? QString::number(state.value("queued_bytes").toDouble() / 4194304 * 100, 'f', 1) + "% / 4 MiB" : "上限 4 MiB");
        reconnects->set(up ? QString::number(state.value("reconnects").toInt()) : "—");
        drops->set(up ? QString::number(state.value("udp_local_dropped").toDouble()) : "—");
        probes->set(peer.value("udp_probe_sent").isDouble() && peer.value("udp_probe_ack").isDouble()
            ? QString("%1 / %2").arg(peer.value("udp_probe_sent").toInteger()).arg(peer.value("udp_probe_ack").toInteger()) : "—");
        const auto review = linkHealth.update(up,state,peer,media);
        qualitySummary->setText(review.summary);
        qualityAdvice->setText(review.advice);
        errors->set(up ? QString("%1 / %2").arg(state.value("udp_auth_rejected").toDouble()).arg(state.value("udp_reply_errors").toDouble()) : "—");
        receivedFps->set(number(hasMedia ? media.value("received_fps") : absent, 1, " FPS"));
        bitrate->set(number(hasMedia ? media.value("video_mbps") : absent, 1, " Mbps"));
        resolution->set(hasMedia && media.value("width").toInt() ? QString("%1 × %2").arg(media.value("width").toInt()).arg(media.value("height").toInt()) : "—");
        render->set(number(hasMedia ? media.value("render_ms") : absent, 2, " ms"));
        hostProcessing->set(number(hasMedia ? media.value("host_processing_ms") : absent, 2, " ms"));
        heroTitle->setText(up ? (hasMedia ? "正在串流 · 设备已连接" : "设备已连接 · 等待媒体会话") : (sun && tun ? "本机服务已就绪" : "主机服务需要检查"));
        heroDetail->setText(fresh ? (up ? "状态来自真实隧道与主控端上报，每秒更新。" : "当前没有已认证隧道会话。") : (tun ? "检测到监听，但当前目录没有可用遥测。若后台仍为旧版，需要在会话结束后升级并重新启动隧道。" : "启动服务后，连接状态与性能数据会出现在这里。"));
        QString health = "等待连接";
        if (up) {
            health = "已连接 · 等待媒体数据";
            if (hasMedia) health = state.value("rtt_ms").toDouble() > 100 || media.value("network_frame_drop_percent").toDouble() > 2 || media.value("queue_ms").toDouble() > 30 ? "连接需关注" : "采样指标正常";
        }
        devices->setVisible(up);
        if (trayStatus) {
            const QString state = up ? "设备已连接" : (sun && tun ? "本机服务运行中" : "需要检查本机服务");
            trayStatus->setText(state);
            tray->setToolTip("MiniStream 被控端 · " + state);
        }
        quality->setText(health);
        quality->setToolTip("经验提示：隧道 RTT > 100 ms、媒体网络丢帧 > 2% 或帧排队 > 30 ms；并非完整体验评分。");
        devices->setRowCount(up ? 1 : 0);
        sessionCount->setText(up ? "1 台在线" : "");
        if (up) {
            QString name = peer.value("device_name").toString("已认证客户端 · 旧版未上报设备名").left(128);
            QString mode = peer.value("transport").toString(state.value("transport").toString());
            mode = mode == "udp" ? "UDP" : mode == "tcp_fallback" ? "TCP 兼容通道" : "探测中";
            const auto seconds = qint64(state.value("connected_seconds").toDouble());
            const QString duration = QString("%1:%2:%3").arg(seconds / 3600, 2, 10, QChar('0')).arg(seconds / 60 % 60, 2, 10, QChar('0')).arg(seconds % 60, 2, 10, QChar('0'));
            const QStringList values{name, mode, duration, hasMedia ? "媒体数据更新中" : "已认证"};
            for (int i = 0; i < 4; ++i) devices->setItem(0, i, new QTableWidgetItem(values[i]));
            deviceDetail->setText(QString("活动 TCP %1 · UDP 流 %2 · 发送队列 %3 · 本地丢弃 %4 · 重连 %5\n%6")
                .arg(state.value("active_tcp_streams").toInt()).arg(state.value("active_udp_flows").toInt())
                .arg(Ui::bytes(qint64(state.value("queued_bytes").toDouble()))).arg(state.value("udp_local_dropped").toDouble()).arg(state.value("reconnects").toInt())
                .arg(hasMedia ? "媒体指标由主控端回传；网络丢帧包含最终无法恢复的视频帧，不等同于 UDP 丢包。" : "需新版主控端且开始串流，才有帧率、丢帧和解码数据。"));
        } else deviceDetail->setText("暂无设备连接。主控端导入邀请后，这里会显示它的名称和连接时长。");
        lastUpdate->setToolTip(identityLimited ? "当前权限无法核验后台进程路径，已核对 PID 与进程名；采样来自所选安装目录。" : "进程路径与采样时间已校验。");
        lastUpdate->setText(fresh ? "● 实时数据 · " + QDateTime::fromMSecsSinceEpoch(qint64(stamp)).toString("HH:mm:ss") : "等待状态更新");
        populateEvents();
        if (pages->currentIndex() == 3) {
            const auto text = logText();
            if (logs->toPlainText() != text) {
                const auto position = logs->verticalScrollBar()->value();
                logs->setPlainText(text);
                logs->verticalScrollBar()->setValue(position);
            }
        }
        if (actionHandle) {
            DWORD result = STILL_ACTIVE;
            if (!GetExitCodeProcess(actionHandle, &result)) result = 1;
            if (result != STILL_ACTIVE) {
                CloseHandle(actionHandle);
                actionHandle = nullptr;
                save->setEnabled(true);
                if (pending == "shutdown") {
                    if (result != 0) {
                        notice->setText("未确认后台已停止，请重试。");
                        openConsole();
                        QMessageBox::warning(this, "未退出 MiniStream", "未能确认后台已停止，请检查服务与诊断后重试。");
                        return;
                    }
                    exiting = true;
                    upnpRenewal.stop();
                    if (tray) tray->hide();
                    qApp->quit();
                    return;
                }
                if (pending == "ipv6") {
                    setupNotice->setText(result ? "IPv6 设置失败，请检查地址、监听端口和管理日志。" : "IPv6 设置已更新。");
                    reloadV6();
                    refreshSetup();
                } else if (pending == "password") {
                    const QString message = result == 0 ? "口令设置已保存。请复制当前口令，在主控端更新后重新连接。"
                        : result == 5 ? "已关闭口令设置。当前口令以服务配置为准。"
                        : "口令设置未确认完成，请运行自检并查看管理日志。";
                    if (result == 0) HostSetup::clearCredential(reinterpret_cast<HWND>(winId()), clipboardSequence);
                    setupNotice->setText(message);
                    notice->setText(message);
                } else if (result != 0) {
                    notice->setText("操作失败，退出码 " + QString::number(result) + "。请查看管理日志。");
                } else if (pending == "save") {
                    notice->setText("配置已保存。请重启相关服务，更新防火墙及主控端端口。");
                    refreshSetup();
                } else {
                    notice->setText("操作已完成，正在重新核对状态。");
                    runSelfCheck();
                }
            }
        }
    }

public:
    explicit Console(const QString &folder) : root(QDir(folder).absolutePath()) {
        setWindowTitle("MiniStream 被控端");
        setWindowIcon(QIcon(QCoreApplication::applicationDirPath() + "/ministream.ico"));
        const auto screen = QGuiApplication::primaryScreen()->availableGeometry();
        resize(qMin(1360, screen.width() - 32), qMin(920, screen.height() - 48));
        setMinimumSize(760, 560);
        setStyleSheet(Ui::styleSheet());
        connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
            setStyleSheet(Ui::styleSheet());
            update();
        });
        auto *base = new QWidget;
        setCentralWidget(base);
        auto *outer = new QHBoxLayout(base);
        outer->setContentsMargins(0, 0, 0, 0);
        outer->setSpacing(0);
        auto *sidebar = new QFrame;
        sidebar->setObjectName("sidebar");
        sideRail = sidebar;
        sidebar->setFixedWidth(width()<900 ? 168 : 202);
        auto *side = new QVBoxLayout(sidebar);
        side->setContentsMargins(12, 21, 12, 17);
        side->setSpacing(8);
        auto *brandRow = new QHBoxLayout;
        auto *logo = Ui::text("");
        logo->setPixmap(QIcon(":/ministream.ico").pixmap(32, 32));
        brandRow->addWidget(logo);
        brandRow->addWidget(Ui::text("MiniStream", "brand"));
        brandRow->addStretch();
        side->addLayout(brandRow);
        side->addSpacing(20);
        pages = new QStackedWidget;
        auto *group = new QButtonGroup(this);
        const QStringList names{"连接", "串流质量", "服务与诊断"};
        const QStringList titles{"你要如何连接", "串流质量", "服务与诊断"};
        const QStringList subtitles{"为主控端生成一份连接邀请。", "查看当前媒体会话与连接趋势。", "检查本机服务、防火墙与登录自启。"};
        for (int i = 0; i < names.size(); ++i) {
            auto *nav = button(names[i], [this, i, titles, subtitles] {
                const bool changed = pages->currentIndex() != i;
                pages->setCurrentIndex(i);
                if (changed && HostSetup::animationsEnabled() && QApplication::isEffectEnabled(Qt::UI_AnimateMenu) &&
                    pages->currentWidget()->graphicsEffect() == nullptr) {
                    auto *page = pages->currentWidget();
                    auto *fade = new QGraphicsOpacityEffect(page);
                    page->setGraphicsEffect(fade);
                    auto *transition = new QPropertyAnimation(fade, "opacity", page);
                    transition->setDuration(165);
                    transition->setStartValue(0.72);
                    transition->setEndValue(1.0);
                    transition->setEasingCurve(QEasingCurve::OutCubic);
                    connect(transition, &QPropertyAnimation::finished, page, [page] { page->setGraphicsEffect(nullptr); });
                    transition->start(QAbstractAnimation::DeleteWhenStopped);
                }
                if (i == 0) refreshSetup();
                static_cast<QScrollArea *>(pages->currentWidget())->verticalScrollBar()->setValue(0);
                headline->setText(titles[i]);
                subtitle->setText(subtitles[i]);
                refresh();
            }, "nav");
            nav->setCheckable(true);
            nav->setIcon(Ui::navigationIcon(i));
            nav->setIconSize(QSize(23,20));
            nav->setMinimumHeight(42);
            nav->setShortcut(QKeySequence(QString("Ctrl+%1").arg(i+1)));
            nav->setToolTip(names[i] + QString("  Ctrl+%1").arg(i+1));
            group->addButton(nav);
            if (i == 0) nav->setChecked(true);
            if (i == 2) serviceNav = nav;
            side->addWidget(nav);
        }
        side->addStretch();
        auto link = [&](const QString &text, const QUrl &url) { side->addWidget(button(text, [url] { QDesktopServices::openUrl(url); }, "nav")); };
        link("Sunshine 管理  ↗", QUrl("https://localhost:47990"));
        link("使用教程  ↗", QUrl("https://ministream.jianhx.com/tutorial.html"));
        link("安装目录  ↗", QUrl::fromLocalFile(root));
        side->addSpacing(12);
        side->addWidget(button("退出并停止服务", [this] { exitHost(); }, "danger"));
        side->addWidget(Ui::text("被控端  " + qApp->applicationVersion(), "sidebarSmall"));
        side->addWidget(Ui::text("Powered by jianhx2026", "sidebarSmall"));
        outer->addWidget(sidebar);
        auto *content = new QWidget;
        auto *body = new QVBoxLayout(content);
        body->setContentsMargins(24, 20, 24, 16);
        body->setSpacing(15);
        auto *header = new QHBoxLayout;
        auto *titleColumn = new QVBoxLayout;
        titleColumn->setSpacing(5);
        headline = Ui::text(titles[0], "title");
        titleColumn->addWidget(headline);
        subtitle = Ui::text(subtitles[0], "muted");
        subtitle->setWordWrap(true);
        titleColumn->addWidget(subtitle);
        header->addLayout(titleColumn, 1);
        lastUpdate = Ui::text("等待状态更新", "small");
        header->addWidget(lastUpdate, 0, Qt::AlignTop);
        header->addSpacing(12);
        auto *reload = button("刷新", [this] { refresh(); });
        reload->setShortcut(QKeySequence::Refresh);
        reload->setToolTip("刷新状态  F5");
        header->addWidget(reload);
        body->addLayout(header);
        const auto addPage = [this](QWidget *page) {
            auto *scroll = new QScrollArea;
            scroll->setWidgetResizable(true);
            scroll->setWidget(page);
            pages->addWidget(scroll);
        };
        addPage(setupPage());
        addPage(qualityPage());
        addPage(servicePage());
        body->addWidget(pages, 1);
        notice = Ui::text("关闭窗口将收起到托盘。要结束后台运行，请选「退出并停止服务」。", "small");
        notice->setWordWrap(true);
        body->addWidget(notice);
        outer->addWidget(content, 1);
        connect(&timer, &QTimer::timeout, this, [this] { refresh(); });
        timer.start(1000);
        clipboardTimer.setSingleShot(true);
        connect(&clipboardTimer, &QTimer::timeout, this, [this] {
            if (!HostSetup::clearCredential(reinterpret_cast<HWND>(winId()), clipboardSequence)) {
                clipboardTimer.start(250);
                return;
            }
            clipboardSequence = 0;
        });
        selfCheck.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) { args->flags |= CREATE_NO_WINDOW; });
        checkDeadline.setSingleShot(true);
        connect(&checkDeadline, &QTimer::timeout, &selfCheck, &QProcess::kill);
        connect(&selfCheck, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
            checkDeadline.stop();
            checkButton->setEnabled(true);
            if (code != 0 || status != QProcess::NormalExit) {
                checkResult->setText("未能完成自检。请检查安装文件、Windows 防火墙和任务计划程序，再重试。");
                return;
            }
            showCheckResults(QJsonDocument::fromJson(selfCheck.readAllStandardOutput()).object());
        });
        connect(&selfCheck, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart) return;
            checkDeadline.stop();
            checkButton->setEnabled(true);
            checkResult->setText("无法启动自检工具，请检查 PowerShell 与安装目录。");
        });
        if (QSystemTrayIcon::isSystemTrayAvailable()) {
            tray = new QSystemTrayIcon(windowIcon(), this);
            auto *menu = new QMenu(this);
            trayStatus = menu->addAction("正在检查主机");
            trayStatus->setEnabled(false);
            menu->addSeparator();
            menu->addAction("打开控制台", this, &Console::openConsole);
            menu->addAction("运行自检", this, [this] { openConsole(); serviceNav->click(); runSelfCheck(); });
            menu->addSeparator();
            menu->addAction("退出并停止服务", this, &Console::exitHost);
            tray->setContextMenu(menu);
            connect(tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) openConsole();
            });
            tray->show();
        }
        refresh();
    }

    void openConsole() {
        showNormal();
        raise();
        activateWindow();
        refresh();
    }

    ~Console() {
        if (actionHandle) CloseHandle(actionHandle);
        if (clipboardSequence) HostSetup::clearCredential(reinterpret_cast<HWND>(winId()), clipboardSequence);
        if (selfCheck.state() != QProcess::NotRunning) {
            selfCheck.disconnect(this);
            selfCheck.kill();
            selfCheck.waitForFinished(1500);
        }
    }

protected:
    void resizeEvent(QResizeEvent *event) override {
        QMainWindow::resizeEvent(event);
        if (sideRail) sideRail->setFixedWidth(width() < 900 ? 168 : 202);
        if (routeArtwork) routeArtwork->setVisible(width()>=900 && selectedRoute()!=PublicIpv4 && !networkBusy);
    }
    void closeEvent(QCloseEvent *event) override {
        if (exiting || qApp->isSavingSession()) { event->accept(); return; }
        if (!tray) { event->ignore(); exitHost(); return; }
        hide();
        event->ignore();
        if (!trayHintShown && QSystemTrayIcon::supportsMessages()) {
            trayHintShown = true;
            tray->showMessage("MiniStream 已最小化到托盘", "Sunshine 和隧道继续在后台运行。点击托盘图标可重新打开。");
        }
    }
};

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setOrganizationName("MiniStream");
    app.setApplicationName("MiniStreamHost");
    app.setApplicationVersion("2.3.7");
    QNetworkProxyFactory::setUseSystemConfiguration(false);
    QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    const QCommandLineOption rootOption("root", "MiniStream Host installation directory.", "path");
    const QCommandLineOption passwordOption("change-password", "Open the tunnel password settings dialog.");
    parser.addOptions({rootOption, passwordOption});
    parser.process(app);
    QString root = QCoreApplication::applicationDirPath();
    if (!QFile::exists(root + "/mslink.exe") && QFile::exists(root + "/../mslink.exe")) root = QDir(root + "/..").absolutePath();
    if (parser.isSet(rootOption)) root = QDir(parser.value(rootOption)).absolutePath();
    const auto canonicalRoot = QDir(root).canonicalPath();
    if (!canonicalRoot.isEmpty()) root = canonicalRoot;
    if (parser.isSet(passwordOption)) return HostSetup::changePassword(root);

    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (!QDir().mkpath(directory)) return 1;
    const auto key = "MiniStreamHost-" + QString::fromLatin1(QCryptographicHash::hash(
        (directory + "/" + root).toCaseFolded().toUtf8(), QCryptographicHash::Sha256).toHex());
    QLockFile instanceLock(directory + "/" + key + ".lock");
    instanceLock.setStaleLockTime(0);
    if (!instanceLock.tryLock()) {
        if (instanceLock.error() != QLockFile::LockFailedError) return 1;
        QElapsedTimer timeout;
        timeout.start();
        do {
            QLocalSocket existing;
            existing.connectToServer(key);
            if (existing.waitForConnected(120)) return 0;
            QThread::msleep(35);
        } while (timeout.elapsed() < 1500);
        QMessageBox::information(nullptr, "MiniStream", "控制台已经在运行，请通过系统托盘打开。");
        return 0;
    }

    Console console(root);
    QLocalServer instance;
    instance.setSocketOptions(QLocalServer::UserAccessOption);
    QObject::connect(&instance, &QLocalServer::newConnection, &console, [&] {
        while (auto *client = instance.nextPendingConnection()) client->deleteLater();
        console.openConsole();
    });
    instance.listen(key);
    console.show();
    return app.exec();
}
