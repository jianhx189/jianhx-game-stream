#pragma once

#include <QtNetwork>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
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

    struct Path {
        QHostAddress local, gateway;
        unsigned index = 0;
    };

    static bool isTunnel(const QNetworkInterface &iface)
    {
        static const QRegularExpression virtualName(
            R"(\b(flclash|clash|mihomo|wintun|tun\d*|tap\d*|wireguard|tailscale|sing-box)\b)",
            QRegularExpression::CaseInsensitiveOption);
        return (iface.type() == QNetworkInterface::Virtual && iface.flags().testFlag(QNetworkInterface::IsPointToPoint))
            || virtualName.match(iface.humanReadableName()).hasMatch();
    }

    // Prefer an on-link default gateway, not a more-specific TUN interception route.
    static Path uplink(const QString& bind = "0.0.0.0")
    {
        Path best;
        quint64 score = ~quint64(0);
        ULONG bytes = 0;
        GetIpForwardTable(nullptr, &bytes, FALSE);
        if (!bytes || bytes > 16*1024*1024) return {};
        QByteArray storage(int(bytes), 0);
        auto *table = reinterpret_cast<MIB_IPFORWARDTABLE*>(storage.data());
        if (GetIpForwardTable(table, &bytes, FALSE) != NO_ERROR) return {};
        for (DWORD i=0; i<table->dwNumEntries; ++i) {
            const auto& row = table->table[i];
            if (row.dwForwardDest || row.dwForwardMask || row.dwForwardType == MIB_IPROUTE_TYPE_INVALID) continue;
            const auto iface = QNetworkInterface::interfaceFromIndex(int(row.dwForwardIfIndex));
            if (isTunnel(iface) || !iface.flags().testFlag(QNetworkInterface::IsUp) || iface.flags().testFlag(QNetworkInterface::IsLoopBack)) continue;
            const QHostAddress next(ntohl(row.dwForwardNextHop));
            for (const auto& entry : iface.addressEntries()) {
                const auto ip = entry.ip();
                if (ip.protocol()!=QAbstractSocket::IPv4Protocol || ip.isLinkLocal() || ip.isLoopback() ||
                    ip.isInSubnet(QHostAddress("198.18.0.0"),15) || (bind!="0.0.0.0" && ip.toString()!=bind)) continue;
                const bool onLink = row.dwForwardNextHop && next!=ip && !next.isMulticast() && !next.isLoopback() &&
                    entry.prefixLength()>0 && next.isInSubnet(ip,entry.prefixLength());
                if (!onLink && !publicIpv4(ip)) continue;
                const quint64 penalty = (iface.type()==QNetworkInterface::Ethernet || iface.type()==QNetworkInterface::Wifi) ? 0 : (1ull<<32);
                const quint64 cost = penalty + row.dwForwardMetric1;
                if (cost >= score) continue;
                score=cost;
                best={ip,onLink ? next : QHostAddress(),unsigned(row.dwForwardIfIndex)};
            }
        }
        return best;
    }

    static QStringList ipv6Candidates()
    {
        QStringList result;
        for (const auto &iface : QNetworkInterface::allInterfaces()) {
            if (isTunnel(iface) || !iface.flags().testFlag(QNetworkInterface::IsUp) || iface.flags().testFlag(QNetworkInterface::IsLoopBack)) continue;
            for (const auto &a : iface.addressEntries()) {
                const auto ip=a.ip();
                if (!ip.isInSubnet(QHostAddress("2000::"),3) || ip.isInSubnet(QHostAddress("2001:db8::"),32) ||
                    ip.isInSubnet(QHostAddress("3fff::"),20) || !ip.scopeId().isEmpty() || a.preferredLifetime().hasExpired()) continue;
                if (a.isPermanent()) result.prepend(ip.toString());
                else result.append(ip.toString());
            }
        }
        result.removeDuplicates();
        return result;
    }

    void discover(std::function<void(Discovery)> done, const QString& bind = "0.0.0.0")
    {
        struct State {
            Discovery result;
            int pending = 2;
        };
        const auto state = std::make_shared<State>();
        const auto finish = [state, done = std::move(done)] {
            if (--state->pending == 0) done(state->result);
        };
        path = uplink(bind);
        state->result.localIp = path.local.toString();
        https("/v1/ip", {}, [state,finish](int status,const QJsonObject& data) {
            const QHostAddress ip(data.value("ip").toString());
            if (status==200 && publicIpv4(ip)) state->result.publicIp=ip.toString();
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
                finishStun();
                break;
            }
        });
        connect(retry, &QTimer::timeout, socket, [sendStun, finishStun, retries = 0]() mutable {
            if (++retries >= 3) finishStun();
            else sendStun();
        });
        retry->start();
        if (pin(socket)) sendStun();
        else finishStun();
    }

    void check(const QString &ip, int tcp, int udp, std::function<void(PortCheck)> done)
    {
        const auto payload = QJsonDocument(QJsonObject{{"ip", ip}, {"tcp", tcp}, {"udp", udp}}).toJson(QJsonDocument::Compact);
        https("/v1/check", payload, [ip, done=std::move(done)](int status,const QJsonObject& data) {
            PortCheck result;
            if (status == 409) result.error = "公网 IPv4 已变更，请重新检测后再校验。";
            else if (status == 429) result.error = "校验请求过于频繁，请稍后重试。";
            else if (status != 200 || data.value("ip").toString() != ip ||
                     !data.value("tcp").isBool() || !data.value("udp").isBool())
                result.error = "暂时连不上外网校验服务，请稍后重试。";
            else {
                result.tcp = data.value("tcp").toBool();
                result.udp = data.value("udp").toBool();
            }
            done(result);
        });
    }

private:
    static constexpr auto VerifierAddress = "82.158.89.75";
    static constexpr int VerifierHttpsPort = 8443;
    static constexpr quint32 StunCookie = 0x2112a442;
    struct Winsock {
        WSADATA data{};
        bool ready = WSAStartup(MAKEWORD(2,2),&data)==0;
        ~Winsock() { if (ready) WSACleanup(); }
    };
    std::shared_ptr<Winsock> winsock = std::make_shared<Winsock>();
    Path path;

    bool pin(QAbstractSocket *socket) const
    {
        if (!path.index || !socket->bind(path.local,0)) return false;
        const DWORD idx = htonl(path.index);
        return setsockopt(SOCKET(socket->socketDescriptor()), IPPROTO_IP, IP_UNICAST_IF,
                          reinterpret_cast<const char*>(&idx),sizeof(idx)) == 0;
    }

    void https(QByteArray resource, QByteArray payload, std::function<void(int,QJsonObject)> done)
    {
        // QNetworkAccessManager may pool a connection on another adapter. Use a new
        // TLS socket, pinned to the same interface as STUN, for each verifier request.
        auto *socket = new QSslSocket(this);
        socket->setProxy(QNetworkProxy::NoProxy);
        auto tls = QSslConfiguration::defaultConfiguration();
        tls.setCaCertificates(QSslCertificate::fromPath(QStringLiteral(":/network_probe_ca.pem")));
        tls.setPeerVerifyMode(QSslSocket::VerifyPeer);
        tls.setProtocol(QSsl::TlsV1_2OrLater);
        socket->setSslConfiguration(tls);
        auto finished = std::make_shared<bool>(false);
        auto finish = [socket,done=std::move(done),finished](int status,QJsonObject data) {
            if (*finished) return;
            *finished = true;
            socket->abort();
            socket->deleteLater();
            done(status,data);
        };
        QTimer::singleShot(8000,socket,[finish] {finish(0,{});});
        connect(socket,&QSslSocket::errorOccurred,socket,[finish](QAbstractSocket::SocketError){finish(0,{});});
        connect(socket,&QSslSocket::encrypted,socket,[socket,resource,payload] {
            QByteArray request = (payload.isEmpty()?QByteArray("GET "):QByteArray("POST ")) + resource +
                " HTTP/1.1\r\nHost: " + VerifierAddress + ":" + QByteArray::number(VerifierHttpsPort) + "\r\nConnection: close\r\n";
            if (!payload.isEmpty()) request += "Content-Type: application/json\r\nContent-Length: " + QByteArray::number(payload.size()) + "\r\n";
            socket->write(request+"\r\n"+payload);
        });
        socket->setReadBufferSize(8192);
        connect(socket,&QSslSocket::readyRead,socket,[socket,finish,bytes=QByteArray()]() mutable {
            bytes += socket->readAll();
            if (bytes.size()>8192) { finish(0,{}); return; }
            const auto end=bytes.indexOf("\r\n\r\n");
            if (end<0) return;
            const auto headers=bytes.left(end).split('\n');
            const int status=headers.first().split(' ').value(1).toInt();
            int length=-1;
            for (const auto& field:headers)
                if (field.toLower().startsWith("content-length:")) length=field.mid(15).trimmed().toInt();
            if (length<1 || length>1024) {finish(0,{});return;}
            if (bytes.size()>=end+4+length) finish(status,QJsonDocument::fromJson(bytes.mid(end+4,length)).object());
        });
        if (!path.index) { finish(0,{}); return; }
        // QSslSocket cannot bind a client before connect on all Qt backends.
        // Establish TCP off the UI thread and transfer only a connected descriptor.
        struct Handle {
            SOCKET fd = INVALID_SOCKET;
            ~Handle() { if (fd!=INVALID_SOCKET) closesocket(fd); }
        };
        auto handle = std::make_shared<Handle>();
        auto *worker = QThread::create([handle, route=path, api=winsock] {
            if (!api->ready) return;
            const SOCKET fd = ::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
            if (fd == INVALID_SOCKET) return;
            sockaddr_in source{}, target{};
            source.sin_family=target.sin_family=AF_INET;
            source.sin_addr.s_addr=htonl(route.local.toIPv4Address());
            target.sin_addr.s_addr=htonl(verifierAddress().toIPv4Address());
            target.sin_port=htons(VerifierHttpsPort);
            const DWORD index=htonl(route.index);
            u_long nonblock=1;
            if (::bind(fd,reinterpret_cast<const sockaddr*>(&source),sizeof(source)) ||
                setsockopt(fd,IPPROTO_IP,IP_UNICAST_IF,reinterpret_cast<const char*>(&index),sizeof(index)) ||
                ioctlsocket(fd,FIONBIO,&nonblock)) { closesocket(fd); return; }
            if (::connect(fd,reinterpret_cast<const sockaddr*>(&target),sizeof(target))) {
                fd_set ready,errors;
                FD_ZERO(&ready); FD_ZERO(&errors); FD_SET(fd,&ready); FD_SET(fd,&errors);
                timeval timeout{4,0};
                if (WSAGetLastError()!=WSAEWOULDBLOCK || ::select(0,nullptr,&ready,&errors,&timeout)!=1 ||
                    !FD_ISSET(fd,&ready)) { closesocket(fd); return; }
            }
            handle->fd=fd;
        });
        connect(worker,&QThread::finished,socket,[socket,finish,handle,finished] {
            if (*finished) return;
            if (handle->fd==INVALID_SOCKET || !socket->setSocketDescriptor(qintptr(handle->fd))) {
                finish(0,{}); return;
            }
            handle->fd=INVALID_SOCKET;
            socket->setPeerVerifyName(QString::fromLatin1(VerifierAddress));
            socket->startClientEncryption();
        },Qt::QueuedConnection);
        connect(worker,&QThread::finished,worker,&QObject::deleteLater);
        worker->start();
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
