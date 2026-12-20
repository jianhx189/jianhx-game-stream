#pragma once

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <QtNetwork>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>
#include <algorithm>
#include <array>
#include <functional>
#include <memory>

// One IPv4 IGD operation. The caller supplies the selected interface and its Windows gateway.
class UpnpMapping final : public QObject {
public:
    struct Result {
        QString problem;
        bool ownsMapping = false;
        int renewalSeconds = 0;
        QHostAddress wan;
    };

    UpnpMapping(QHostAddress local, QHostAddress gateway, QHostAddress publicIp, int tcp, int udp,
                QString owner, std::function<void(Result)> completed, QObject *parent)
        : QObject(parent), local(local), gateway(gateway), publicIp(publicIp), owner(std::move(owner)),
          completed(std::move(completed)), ports{{{"TCP", tcp}, {"UDP", udp}}}
    {
        http.setProxy(QNetworkProxy::NoProxy);
        discovery.setProxy(QNetworkProxy::NoProxy);
    }

    // Read-only discovery never enters the mapping or lease renewal code.
    void inspectWan()
    {
        readOnly = true;
        start();
    }

    void start()
    {
        if (!discovery.bind(local)) {
            finish("无法绑定用于 UPnP 检测的本机 IPv4。");
            return;
        }
        for (const auto &iface : QNetworkInterface::allInterfaces()) {
            const auto addresses = iface.addressEntries();
            if (std::any_of(addresses.begin(), addresses.end(), [this](const auto &entry) { return entry.ip() == local; })) {
                interfaceIndex = iface.index();
                const DWORD index = htonl(interfaceIndex);
                if (!directGateway() || setsockopt(SOCKET(discovery.socketDescriptor()), IPPROTO_IP,
                        IP_UNICAST_IF, reinterpret_cast<const char*>(&index), sizeof(index)) != 0) {
                    finish("无法直连所选网卡的网关，请检查代理或 VPN 路由。");
                    return;
                }
                discovery.setMulticastInterface(iface);
                break;
            }
        }
        if (!interfaceIndex) { finish("网卡已变更，请重新检测。"); return; }
        connect(&discovery, &QUdpSocket::readyRead, this, [this] {
            while (discovery.hasPendingDatagrams()) {
                const auto packet = discovery.receiveDatagram(4096);
                if (packet.senderAddress() != gateway || locations.size() >= 6) continue;
                const auto lines = packet.data().split('\n');
                if (lines.isEmpty() || !lines.constFirst().startsWith("HTTP/1.1 200 ")) continue;
                for (const auto &line : lines) {
                    if (!line.toLower().startsWith("location:")) continue;
                    const auto url = QUrl::fromEncoded(line.mid(9).trimmed(), QUrl::StrictMode);
                    if (routerUrl(url) && !locations.contains(url)) locations.append(url);
                }
            }
        });
        const QHostAddress multicast("239.255.255.250");
        for (const auto &version : {"1", "2"}) {
            const QByteArray data = QByteArray("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\n"
                                               "MAN: \"ssdp:discover\"\r\nMX: 2\r\n"
                                               "ST: urn:schemas-upnp-org:device:InternetGatewayDevice:") + version + "\r\n\r\n";
            discovery.writeDatagram(data, gateway, 1900);
            discovery.writeDatagram(data, multicast, 1900);
        }
        QTimer::singleShot(2350, this, [this] {
            discovery.close();
            nextService();
        });
    }

private:
    using Fields = QList<QPair<QString, QString>>;
    struct Service { QString type; QUrl url; };
    struct Reply { bool ok = false; QHash<QString, QString> fields; int error() const { return fields.value("errorCode").toInt(); } };
    struct Port {
        QString protocol;
        int number;
        bool missing = false;
        bool owned = false;
        bool added = false;
        int lease = 0;
    };

    static constexpr int LeaseSeconds = 3600;
    static constexpr int MaxBody = 192 * 1024;
    QHostAddress local, gateway, publicIp;
    QString owner;
    std::function<void(Result)> completed;
    std::array<Port, 2> ports;
    QNetworkAccessManager http;
    QUdpSocket discovery;
    QList<QUrl> locations;
    QList<Service> services;
    Service selected;
    bool wanMismatch = false;
    bool readOnly = false;
    QHostAddress observedWan;
    DWORD interfaceIndex = 0;

    bool directGateway() const
    {
        // QNAM uses the system route to the numeric gateway. Reject a TUN route,
        // even when a different route exists for the selected source address.
        MIB_IPFORWARDROW row{};
        return interfaceIndex && GetBestRoute(htonl(gateway.toIPv4Address()), 0, &row) == NO_ERROR &&
            row.dwForwardIfIndex == interfaceIndex && row.dwForwardType == MIB_IPROUTE_TYPE_DIRECT;
    }
    bool cleanupFailed = false;

    bool routerUrl(const QUrl &url) const
    {
        // Both the descriptor and the SOAP endpoint must stay on the selected gateway.
        return url.isValid() && url.scheme() == "http" && QHostAddress(url.host()) == gateway &&
            url.userInfo().isEmpty() && !url.hasFragment() && url.port(80) > 0;
    }

    void request(const QUrl &url, const QByteArray &body, const QByteArray &action,
                 std::function<void(QByteArray, int)> done)
    {
        if (!directGateway()) { done({}, 0); return; }
        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        req.setTransferTimeout(2200);
        if (!action.isEmpty()) {
            req.setHeader(QNetworkRequest::ContentTypeHeader, "text/xml; charset=\"utf-8\"");
            req.setRawHeader("SOAPAction", action);
        }
        auto *reply = action.isEmpty() ? http.get(req) : http.post(req, body);
        QTimer::singleShot(3200, reply, [reply] { if (reply->isRunning()) reply->abort(); });
        const auto data = std::make_shared<QByteArray>();
        const auto drain = [reply, data] { data->append(reply->read(MaxBody + 1 - data->size())); };
        connect(reply, &QNetworkReply::readyRead, this, [reply, data, drain] {
            drain();
            if (data->size() > MaxBody) reply->abort();
        });
        connect(reply, &QNetworkReply::finished, this, [reply, data, drain, done = std::move(done)] {
            drain();
            const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            reply->deleteLater();
            done(data->size() <= MaxBody ? *data : QByteArray(), status);
        });
    }

    void nextService()
    {
        if (!services.isEmpty()) {
            selected = services.takeFirst();
            soap("GetExternalIPAddress", {}, [this](const Reply &reply) {
                const QHostAddress wan(reply.fields.value("NewExternalIPAddress"));
                if (reply.ok && wan.protocol() == QAbstractSocket::IPv4Protocol && wan.toIPv4Address()) {
                    observedWan = wan;
                    if (readOnly && (wan == publicIp || publicIp.isNull())) { finish({}); return; }
                }
                if (!readOnly && reply.ok && wan == publicIp) {
                    inspect(0);
                } else {
                    wanMismatch |= reply.ok && !wan.isNull();
                    nextService();
                }
            });
            return;
        }
        if (locations.isEmpty()) {
            finish(wanMismatch ? "路由器的 WAN IPv4 与公网出口不一致，可能有多层 NAT。可改用 FRP。"
                : "未找到可用的 UPnP 网关。请检查路由器是否开启 UPnP，或改用 FRP。");
            return;
        }
        const auto description = locations.takeFirst();
        request(description, {}, {}, [this, description](const QByteArray &body, int status) {
            if (status == 200) parseDescription(body, description);
            nextService();
        });
    }

    void parseDescription(const QByteArray &body, const QUrl &description)
    {
        QXmlStreamReader xml(body);
        QUrl base = description;
        QList<QPair<QString, QString>> candidates;
        while (!xml.atEnd()) {
            if (xml.readNext() == QXmlStreamReader::DTD) return;
            if (!xml.isStartElement()) continue;
            if (xml.name() == u"URLBase") {
                const auto advertised = QUrl(xml.readElementText().trimmed(), QUrl::StrictMode);
                if (routerUrl(advertised)) base = advertised;
            } else if (xml.name() == u"service") {
                QString type, control;
                while (xml.readNextStartElement()) {
                    if (xml.name() == u"serviceType") type = xml.readElementText().trimmed();
                    else if (xml.name() == u"controlURL") control = xml.readElementText().trimmed();
                    else xml.skipCurrentElement();
                }
                if (!control.isEmpty() && (type == "urn:schemas-upnp-org:service:WANIPConnection:2" ||
                    type == "urn:schemas-upnp-org:service:WANIPConnection:1" ||
                    type == "urn:schemas-upnp-org:service:WANPPPConnection:1")) candidates.append({type, control});
            }
        }
        if (xml.hasError()) return;
        for (const auto &candidate : candidates) {
            const auto url = base.resolved(QUrl(candidate.second, QUrl::StrictMode));
            if (routerUrl(url) && services.size() < 8) services.append({candidate.first, url});
        }
    }

    void soap(const QString &action, const Fields &fields, std::function<void(Reply)> done)
    {
        QByteArray body;
        QXmlStreamWriter out(&body);
        out.writeStartDocument();
        out.writeStartElement("s:Envelope");
        out.writeNamespace("http://schemas.xmlsoap.org/soap/envelope/", "s");
        out.writeAttribute("s:encodingStyle", "http://schemas.xmlsoap.org/soap/encoding/");
        out.writeStartElement("s:Body");
        out.writeStartElement("u:" + action);
        out.writeNamespace(selected.type, "u");
        for (const auto &field : fields) out.writeTextElement(field.first, field.second);
        out.writeEndDocument();
        const auto header = ('"' + selected.type + '#' + action + '"').toLatin1();
        request(selected.url, body, header, [action, done = std::move(done)](const QByteArray &data, int status) {
            QXmlStreamReader xml(data);
            Reply reply;
            bool matched = false;
            while (!xml.atEnd()) {
                if (xml.readNext() == QXmlStreamReader::DTD) { done({}); return; }
                if (!xml.isStartElement()) continue;
                const auto name = xml.name().toString();
                if (name == action + "Response") matched = true;
                if (name.startsWith("New") || name == "errorCode") reply.fields.insert(name, xml.readElementText().trimmed());
            }
            if (xml.hasError()) { done({}); return; }
            reply.ok = status == 200 && matched && reply.error() == 0;
            done(reply);
        });
    }

    static Fields identity(const Port &port)
    {
        return {{"NewRemoteHost", {}}, {"NewExternalPort", QString::number(port.number)}, {"NewProtocol", port.protocol}};
    }

    bool exactTarget(const Port &port, const Reply &reply) const
    {
        return reply.ok && reply.fields.value("NewInternalPort").toInt() == port.number &&
            QHostAddress(reply.fields.value("NewInternalClient")) == local;
    }

    static bool enabled(const Reply &reply)
    {
        const auto value = reply.fields.value("NewEnabled");
        return value == "1" || value == "true";
    }

    void inspect(size_t index)
    {
        if (index == ports.size()) { makeMapping(0); return; }
        auto &port = ports[index];
        soap("GetSpecificPortMappingEntry", identity(port), [this, index](const Reply &reply) {
            auto &port = ports[index];
            if (reply.error() == 714) port.missing = true;
            else if (!reply.ok) { finish("路由器未能核对端口占用，未请求映射。"); return; }
            else if (!exactTarget(port, reply) || !enabled(reply)) {
                finish(QString("路由器上的 %1 %2 已有其他映射或该规则已停用。请检查现有规则。")
                    .arg(port.protocol).arg(port.number));
                return;
            } else {
                port.lease = reply.fields.value("NewLeaseDuration").toInt();
                port.owned = reply.fields.value("NewPortMappingDescription") == owner;
            }
            inspect(index + 1);
        });
    }

    void makeMapping(size_t index)
    {
        if (index == ports.size()) { finish({}); return; }
        auto &port = ports[index];
        if (!port.missing && !port.owned) { makeMapping(index + 1); return; }
        auto fields = identity(port);
        fields.append({{"NewInternalPort", QString::number(port.number)}, {"NewInternalClient", local.toString()},
                       {"NewEnabled", "1"}, {"NewPortMappingDescription", owner}, {"NewLeaseDuration", QString::number(LeaseSeconds)}});
        // Even a timed-out request may have modified this router. Roll back only newly added rules whose ownership can be verified.
        port.added = port.missing;
        soap("AddPortMapping", fields, [this, index](const Reply &reply) {
            if (!reply.ok) {
                const auto error = reply.error() == 725 ? QString("路由器只支持永久 UPnP 映射。可改用手动映射或 FRP。") :
                    QString("路由器未能建立 %1 %2 的 UPnP 映射。").arg(ports[index].protocol).arg(ports[index].number);
                rollback(int(ports.size()) - 1, error);
                return;
            }
            confirmMapping(index);
        });
    }

    void confirmMapping(size_t index)
    {
        soap("GetSpecificPortMappingEntry", identity(ports[index]), [this, index](const Reply &reply) {
            auto &port = ports[index];
            const int lease = reply.fields.value("NewLeaseDuration").toInt();
            if (!exactTarget(port, reply) || !enabled(reply) || reply.fields.value("NewPortMappingDescription") != owner || lease < 60) {
                rollback(int(ports.size()) - 1, "路由器未确认本次临时映射。已尝试撤销本次新建规则。");
                return;
            }
            port.owned = true;
            port.lease = lease;
            makeMapping(index + 1);
        });
    }

    void rollback(int index, const QString &reason)
    {
        if (index < 0) {
            finish(cleanupFailed ? reason + " 部分新建规则无法确认已清理，请检查路由器。" : reason);
            return;
        }
        const auto &port = ports[size_t(index)];
        if (!port.added) { rollback(index - 1, reason); return; }
        soap("GetSpecificPortMappingEntry", identity(port), [this, index, reason](const Reply &reply) {
            const auto &port = ports[size_t(index)];
            if (!exactTarget(port, reply) || reply.fields.value("NewPortMappingDescription") != owner) {
                cleanupFailed |= !reply.ok && reply.error() != 714;
                rollback(index - 1, reason);
                return;
            }
            soap("DeletePortMapping", identity(port), [this, index, reason](const Reply &reply) {
                cleanupFailed |= !reply.ok && reply.error() != 714;
                rollback(index - 1, reason);
            });
        });
    }

    void finish(const QString &problem)
    {
        Result result{problem};
        result.wan = observedWan;
        int lease = LeaseSeconds;
        if (problem.isEmpty()) for (const auto &port : ports) {
            if (port.owned) {
                result.ownsMapping = true;
                lease = qMin(lease, port.lease);
            }
        }
        if (result.ownsMapping) result.renewalSeconds = qMax(1, lease / 2);
        const auto done = std::move(completed);
        deleteLater();
        done(result);
    }
};
