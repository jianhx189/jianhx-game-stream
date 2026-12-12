#pragma once
#include <QtNetwork>
#include <QMessageAuthenticationCode>
#include <functional>

// Validate the exact peer on both transports without consuming a pairing ticket.
inline void checkV6Peer(QObject* parent, const QHostAddress& address, quint16 tcpPort, quint16 udpPort,
                        const QByteArray& key, std::function<void(bool,bool)> completed)
{
    struct Check : QObject {
        QTcpSocket tcp;
        QUdpSocket udp;
        QTimer timer;
        bool hello = false, ack = false, finished = false;
        int ticks = 0;
    };
    auto *c = new Check;
    c->setParent(parent);
    c->tcp.setProxy(QNetworkProxy::NoProxy);
    c->udp.setProxy(QNetworkProxy::NoProxy);
    c->tcp.setReadBufferSize(12);
    QByteArray query("MS6TEST?");
    for (int i=0; i<4; ++i) {
        const quint32 random = QRandomGenerator::system()->generate();
        query.append(reinterpret_cast<const char*>(&random), sizeof(random));
    }
    const auto sign = [&key](QByteArray msg) {
        return msg + QMessageAuthenticationCode::hash(msg, key, QCryptographicHash::Sha256);
    };
    const auto request = sign(query);
    query[7] = '!';
    const auto expected = sign(query);
    const auto finish = [c,completed] {
        if (c->finished || (!(c->hello && c->ack) && c->ticks < 5)) return;
        c->finished = true;
        c->timer.stop();
        c->tcp.abort();
        c->udp.close();
        c->deleteLater();
        completed(c->hello,c->ack);
    };
    QObject::connect(&c->tcp,&QTcpSocket::readyRead,c,[c,finish] {
        if (c->tcp.bytesAvailable() < 12) return;
        const auto hello = c->tcp.read(12);
        c->hello = hello.left(8) == QByteArray::fromHex("0400000001000000") && hello.mid(8) != QByteArray(4,0);
        finish();
    });
    QObject::connect(&c->udp,&QUdpSocket::readyRead,c,[c,address,udpPort,expected,finish] {
        while (c->udp.hasPendingDatagrams()) {
            const auto packet = c->udp.receiveDatagram(64);
            if (packet.senderAddress()==address && packet.senderPort()==udpPort && packet.data()==expected) {
                c->ack = true;
                finish();
                return;
            }
        }
    });
    const auto send = [c,request,address,udpPort] {
        if (!c->ack) c->udp.writeDatagram(request,address,udpPort);
    };
    QObject::connect(&c->timer,&QTimer::timeout,c,[c,finish,send] {
        if (++c->ticks < 5) send();
        finish();
    });
    c->timer.start(650);
    c->tcp.connectToHost(address,tcpPort);
    if (c->udp.bind(QHostAddress::AnyIPv6)) send();
}
