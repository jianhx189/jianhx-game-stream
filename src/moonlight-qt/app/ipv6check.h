#pragma once
#include <QtNetwork>
#include <QMessageAuthenticationCode>
#include <algorithm>
#include <functional>

// Read only the tunnel greeting. A probe never authenticates a session or uses
// a pairing ticket. Every reply must match a fresh signed, family-specific nonce.
inline void checkPeerPath(QObject* parent, const QHostAddress& address, quint16 tcpPort, quint16 udpPort,
                          const QByteArray& key, bool testUdp, std::function<void(QVariantMap)> completed)
{
    struct Check : QObject {
        QTcpSocket tcp;
        QUdpSocket udp;
        QElapsedTimer elapsed;
        QHash<QByteArray,qint64> pending;
        QList<int> rtts;
        bool hello = false, finished = false;
    };
    auto *c = new Check;
    c->setParent(parent);
    c->tcp.setProxy(QNetworkProxy::NoProxy);
    c->udp.setProxy(QNetworkProxy::NoProxy);
    c->tcp.setReadBufferSize(12);
    c->elapsed.start();
    const auto finish = [c,completed,testUdp](bool timeout) {
        if (c->finished || (!timeout && (!c->hello || (testUdp && c->rtts.size() < 3)))) return;
        c->finished = true;
        c->tcp.abort();
        c->udp.close();
        std::sort(c->rtts.begin(), c->rtts.end());
        const int n = int(c->rtts.size());
        const int median = n ? (c->rtts[(n-1)/2] + c->rtts[n/2] + 1) / 2 : -1;
        c->deleteLater();
        completed({{"tcpOk",c->hello},{"udpOk",n > 0},{"received",n},{"ms",median},
                   {"checked",testUdp},{"ready",c->hello && (!testUdp || n > 0)}});
    };
    QObject::connect(&c->tcp,&QTcpSocket::readyRead,c,[c,finish] {
        if (c->finished || c->tcp.bytesAvailable() < 12) return;
        const auto hello = c->tcp.read(12);
        c->hello = hello.left(8) == QByteArray::fromHex("0400000001000000") && hello.mid(8) != QByteArray(4,0);
        c->tcp.abort();
        finish(false);
    });
    QObject::connect(&c->udp,&QUdpSocket::readyRead,c,[c,address,udpPort,finish] {
        while (!c->finished && c->udp.hasPendingDatagrams()) {
            const auto packet = c->udp.receiveDatagram(64);
            if (packet.senderAddress()!=address || packet.senderPort()!=udpPort) continue;
            const auto it = c->pending.find(packet.data());
            if (it == c->pending.end()) continue;
            c->rtts.append(int(c->elapsed.elapsed() - it.value()));
            c->pending.erase(it);
            if (c->rtts.size()==3) { finish(false); return; }
        }
    });
    QTimer::singleShot(2600, c, [finish] { finish(true); });
    c->tcp.connectToHost(address,tcpPort);
    const bool ipv6 = address.protocol() == QAbstractSocket::IPv6Protocol;
    if (!testUdp || !c->udp.bind(ipv6 ? QHostAddress::AnyIPv6 : QHostAddress::AnyIPv4)) return;
    const auto send = [c,address,udpPort,ipv6,key] {
        if (c->finished) return;
        QByteArray query(ipv6 ? "MS6TEST?" : "MS4TEST?");
        for (int i=0; i<4; ++i) {
            const quint32 random = QRandomGenerator::system()->generate();
            query.append(reinterpret_cast<const char*>(&random), sizeof(random));
        }
        const auto sign = [&key](const QByteArray& msg) {
            return msg + QMessageAuthenticationCode::hash(msg, key, QCryptographicHash::Sha256);
        };
        const auto request = sign(query);
        query[7] = '!';
        c->pending.insert(sign(query),c->elapsed.elapsed());
        c->udp.writeDatagram(request,address,udpPort);
    };
    send();
    QTimer::singleShot(350,c,send);
    QTimer::singleShot(700,c,send);
}
