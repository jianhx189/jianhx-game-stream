#pragma once

#include <QtNetwork>
#include <QtEndian>
#include <functional>
#include <memory>

class NetworkProbe final : public QObject {
public:
    struct Discovery {
        QString publicIp;
        QString localIp;
        QString stunIp;
    };

    struct PortCheck {
        bool tcp = false;
        bool udp = false;
        QString error;
    };

    explicit NetworkProbe(QObject *parent) : QObject(parent)
    {
        manager.setProxy(QNetworkProxy::NoProxy);
    }

    static bool publicIpv4(const QHostAddress &address)
    {
        if (address.protocol() != QAbstractSocket::IPv4Protocol) return false;
        const quint32 ip = address.toIPv4Address();
        return (ip >> 24) != 0 && (ip >> 24) != 10 && (ip >> 24) != 127 && (ip >> 24) < 224 &&
            (ip >> 22) != 0x191 && (ip >> 16) != 0xa9fe && (ip >> 20) != 0xac1 &&
            (ip >> 8) != 0xc00000 && (ip >> 8) != 0xc00002 && (ip >> 16) != 0xc0a8 &&
            (ip >> 17) != 0x6309 && (ip >> 8) != 0xc63364 && (ip >> 8) != 0xcb0071;
    }

    static QHostAddress verifierAddress() { return QHostAddress(VerifierAddress); }

    void discover(std::function<void(Discovery)> done)
    {
        struct State {
            Discovery result;
            int pending = 2;
        };
        const auto state = std::make_shared<State>();
        const auto finish = [state, done = std::move(done)] {
            if (--state->pending == 0) done(state->result);
        };
        auto *http = manager.get(request("/v1/ip"));
        connect(http, &QNetworkReply::finished, this, [http, state, finish] {
            if (http->error() == QNetworkReply::NoError) {
                const QHostAddress ip(body(http).value("ip").toString());
                if (publicIpv4(ip)) state->result.publicIp = ip.toString();
            }
            http->deleteLater();
            finish();
        });

        auto *socket = new QUdpSocket(this);
        socket->setProxy(QNetworkProxy::NoProxy);
        auto *retry = new QTimer(socket);
        retry->setInterval(750);
        const QHostAddress stunAddress(VerifierAddress);
        const quint16 stunPort = 3478;
        QByteArray query(20, '\0');
        qToBigEndian<quint16>(1, query.data());
        qToBigEndian<quint32>(StunCookie, query.data() + 4);
        for (int offset = 8; offset < query.size(); offset += 4)
            qToBigEndian(QRandomGenerator::system()->generate(), query.data() + offset);
        const auto finishStun = [socket, retry, finish] {
            if (!retry->isActive()) return;
            retry->stop();
            socket->close();
            socket->deleteLater();
            finish();
        };
        const auto sendStun = [socket, query, stunAddress, stunPort] { socket->writeDatagram(query, stunAddress, stunPort); };
        connect(socket, &QUdpSocket::readyRead, socket, [socket, query, state, finishStun, stunAddress, stunPort] {
            while (socket->hasPendingDatagrams()) {
                const auto datagram = socket->receiveDatagram(1024);
                if (datagram.senderAddress() != stunAddress || datagram.senderPort() != stunPort) continue;
                const auto ip = mappedAddress(datagram.data(), query);
                if (ip.isEmpty()) continue;
                state->result.stunIp = ip;
                const auto local = datagram.destinationAddress();
                if (local.protocol() == QAbstractSocket::IPv4Protocol && local != QHostAddress::AnyIPv4)
                    state->result.localIp = local.toString();
                finishStun();
                break;
            }
        });
        connect(retry, &QTimer::timeout, socket, [sendStun, finishStun, retries = 0]() mutable {
            if (++retries >= 3) finishStun();
            else sendStun();
        });
        retry->start();
        if (socket->bind(QHostAddress::AnyIPv4)) sendStun();
        else finishStun();
    }

    void check(const QString &ip, int tcp, int udp, std::function<void(PortCheck)> done)
    {
        auto req = request("/v1/check");
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        const auto data = QJsonDocument(QJsonObject{{"ip", ip}, {"tcp", tcp}, {"udp", udp}}).toJson(QJsonDocument::Compact);
        auto *reply = manager.post(req, data);
        connect(reply, &QNetworkReply::finished, this, [reply, ip, done = std::move(done)] {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const auto data = body(reply);
            PortCheck result;
            if (status == 409) result.error = "公网 IPv4 已变更，请重新检测后再校验。";
            else if (status == 429) result.error = "校验请求过于频繁，请稍后重试。";
            else if (reply->error() != QNetworkReply::NoError || data.value("ip").toString() != ip ||
                     !data.value("tcp").isBool() || !data.value("udp").isBool())
                result.error = "暂时连不上外网校验服务，请稍后重试。";
            else {
                result.tcp = data.value("tcp").toBool();
                result.udp = data.value("udp").toBool();
            }
            reply->deleteLater();
            done(result);
        });
    }

private:
    static constexpr auto VerifierAddress = "82.158.89.75";
    static constexpr int VerifierHttpsPort = 8443;
    static constexpr quint32 StunCookie = 0x2112a442;
    QNetworkAccessManager manager;

    static QNetworkRequest request(const QString &path)
    {
        QUrl url;
        url.setScheme(QStringLiteral("https"));
        url.setHost(QString::fromLatin1(VerifierAddress));
        url.setPort(VerifierHttpsPort);
        url.setPath(path);
        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setTransferTimeout(7000);
        auto tls = QSslConfiguration::defaultConfiguration();
        tls.setCaCertificates(QSslCertificate::fromPath(QStringLiteral(":/network_probe_ca.pem")));
        tls.setPeerVerifyMode(QSslSocket::VerifyPeer);
        tls.setProtocol(QSsl::TlsV1_2OrLater);
        req.setSslConfiguration(tls);
        return req;
    }

    static QJsonObject body(QNetworkReply *reply)
    {
        return QJsonDocument::fromJson(reply->read(1025)).object();
    }

    static QString mappedAddress(const QByteArray &reply, const QByteArray &query)
    {
        if (reply.size() < 20 || qFromBigEndian<quint16>(reply.constData()) != 0x0101 ||
            qFromBigEndian<quint16>(reply.constData() + 2) != reply.size() - 20 || reply.mid(4, 16) != query.mid(4, 16))
            return {};
        for (qsizetype offset = 20; offset + 4 <= reply.size();) {
            const auto *attr = reply.constData() + offset;
            const auto type = qFromBigEndian<quint16>(attr);
            const qsizetype length = qFromBigEndian<quint16>(attr + 2);
            const qsizetype padded = (length + 3) & ~qsizetype(3);
            if (offset + 4 + padded > reply.size()) return {};
            if (type == 0x0020 && length == 8 && attr[5] == 1) {
                const QHostAddress address(qFromBigEndian<quint32>(attr + 8) ^ StunCookie);
                return publicIpv4(address) ? address.toString() : QString();
            }
            offset += 4 + padded;
        }
        return {};
    }
};
