#pragma once
#include "network_probe.h"

// RFC 6886. Discovery only sends opcode 0. Port requests are separate, explicit
// operations. NAT-PMP has no ownership token, so never delete a router rule.
class NatPmp final : public QObject {
public:
    struct Result {
        QHostAddress wan;
        QString problem;
        int renewalSeconds = 0;
    };
    using Done = std::function<void(Result)>;
    static void inspect(QObject *parent, const NetworkProbe::Path &path, Done done) {
        (new NatPmp(parent, path, {}, 0, 0, std::move(done)))->start();
    }
    static void map(QObject *parent, const NetworkProbe::Path &path, QHostAddress wan,
                    quint16 tcp, quint16 udp, Done done) {
        if (!NetworkProbe::publicIpv4(wan) || !tcp || !udp || tcp == udp) {
            done({{}, "请先确认公网地址与两个独立的隧道端口。"});
            return;
        }
        (new NatPmp(parent, path, wan, tcp, udp, std::move(done)))->start();
    }

private:
    static constexpr quint16 GatewayPort = 5351;
    static constexpr quint32 Lifetime = 300;
    NetworkProbe::Path path;
    QHostAddress expected;
    quint16 tcp, udp;
    Done done;
    QUdpSocket socket;
    QTimer timeout;
    int op = 0, attempts = 0;
    quint32 lease = Lifetime;
    Result result;

    NatPmp(QObject *parent, NetworkProbe::Path path, QHostAddress expected,
           quint16 tcp, quint16 udp, Done done)
        : QObject(parent), path(path), expected(expected), tcp(tcp), udp(udp), done(std::move(done)) {}

    void start() {
        socket.setProxy(QNetworkProxy::NoProxy);
        const DWORD idx = htonl(path.index);
        if (!path.index || path.gateway.protocol() != QAbstractSocket::IPv4Protocol ||
            !socket.bind(path.local) ||
            setsockopt(SOCKET(socket.socketDescriptor()), IPPROTO_IP, IP_UNICAST_IF,
                       reinterpret_cast<const char*>(&idx), sizeof(idx)) != 0) {
            finish("无法绑定直连网卡，请重新检测。");
            return;
        }
        timeout.setSingleShot(true);
        connect(&timeout, &QTimer::timeout, this, [this] { transmit(); });
        connect(&socket, &QUdpSocket::readyRead, this, [this] { receive(); });
        transmit();
    }
    quint16 port() const { return op == 2 ? tcp : udp; }

    void transmit() {
        if (attempts >= 3) {
            finish("网关未响应 NAT-PMP。可使用 UPnP、IPv6 或 FRP。");
            return;
        }
        QByteArray request(op ? 12 : 2, '\0');
        request[1] = char(op);
        if (op) {
            qToBigEndian<quint16>(port(), request.data()+4);
            qToBigEndian<quint16>(port(), request.data()+6);
            qToBigEndian<quint32>(Lifetime, request.data()+8);
        }
        if (socket.writeDatagram(request, path.gateway, GatewayPort) != request.size()) {
            finish("NAT-PMP 请求发送失败，请检查直连网卡。");
            return;
        }
        timeout.start(250 << attempts++);
    }

    void receive() {
        while (done && socket.hasPendingDatagrams()) {
            const auto packet = socket.receiveDatagram(64);
            if (packet.senderAddress() != path.gateway || packet.senderPort() != GatewayPort) continue;
            const auto body = packet.data();
            if (body.size() < 8 || body[0] != 0 || quint8(body[1]) != 128+op) continue;
            const auto *p = body.constData();
            if (qFromBigEndian<quint16>(p+2)) {
                finish("路由器拒绝了 NAT-PMP 请求，请检查路由器设置。");
                return;
            }
            if (!op) {
                if (body.size() != 12) continue;
                result.wan = QHostAddress(qFromBigEndian<quint32>(p+8));
                if (expected.isNull()) { finish({}); return; }
                if (result.wan != expected) {
                    finish("网关 WAN 与直连出口不一致，未申请映射。");
                    return;
                }
                op = 2;
            } else {
                if (body.size() != 16 || qFromBigEndian<quint16>(p+8) != port()) continue;
                const auto external = qFromBigEndian<quint16>(p+10);
                const auto duration = qFromBigEndian<quint32>(p+12);
                if (external != port() || duration < 60) {
                    finish(QString("网关未确认 %1 %2 的同端口临时映射，请改用手动映射。")
                        .arg(op == 2 ? "TCP" : "UDP").arg(port()));
                    return;
                }
                lease = qMin(lease, duration);
                if (op == 1) {
                    result.renewalSeconds = int(lease / 2);
                    finish({});
                    return;
                }
                op = 1;
            }
            attempts = 0;
            transmit();
            return;
        }
    }

    void finish(QString problem) {
        timeout.stop();
        socket.close();
        result.problem = problem;
        if (op && !problem.isEmpty()) result.problem += " 已申请的租约不再续期，将由网关回收。";
        auto callback = std::move(done);
        deleteLater();
        callback(result);
    }
};
