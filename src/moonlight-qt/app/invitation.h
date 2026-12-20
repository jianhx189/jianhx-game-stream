#pragma once
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QVariantMap>

inline bool publicV6(const QString& host)
{
    const QHostAddress ip(host);
    return ip.protocol() == QAbstractSocket::IPv6Protocol && ip.scopeId().isEmpty() && ip.toString() == host &&
           ip.isInSubnet(QHostAddress("2000::"), 3) && !ip.isInSubnet(QHostAddress("2001:db8::"), 32) &&
           !ip.isInSubnet(QHostAddress("3fff::"), 20);
}

// New automatic checks are limited to numeric public endpoints on an invitation.
inline bool publicV4(const QHostAddress &address)
{
    if (address.protocol() != QAbstractSocket::IPv4Protocol) return false;
    const quint32 ip = address.toIPv4Address();
    return (ip >> 24) != 0 && (ip >> 24) != 10 && (ip >> 24) != 127 && (ip >> 24) < 224 &&
        (ip >> 22) != 0x191 && (ip >> 16) != 0xa9fe && (ip >> 20) != 0xac1 &&
        (ip >> 8) != 0xc00000 && (ip >> 8) != 0xc00002 && (ip >> 16) != 0xc0a8 &&
        (ip >> 17) != 0x6309 && (ip >> 8) != 0xc63364 && (ip >> 8) != 0xcb0071;
}

inline QVariantMap decodeInvitation(const QString &url)
{
    const QString prefix = QStringLiteral("ministream://connect/#");
    if (!url.startsWith(prefix) || url.size() > 2048) return {};
    const auto payload = url.mid(prefix.size());
    static const QRegularExpression encoded("\\A[A-Za-z0-9_-]+\\z"), secret("\\A[A-Za-z0-9_.@-]{1,64}\\z");
    if (!encoded.match(payload).hasMatch()) return {};
    const auto bytes = QByteArray::fromBase64(payload.toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    const auto data = QJsonDocument::fromJson(bytes).object();
    const QString host = data.value("ip").toString(), mode = data.value("mode").toString();
    const QHostAddress ip(host);
    const bool only6 = data.value("route").toString() == "public-ipv6";
    const bool dual = data.contains("ip6");
    const bool extra = data.contains("alt6");
    if (data.contains("probe") && (data.value("probe").toInt() != 1 || mode != "frp" ||
        data.value("key").toString().size() < 12 || !publicV4(ip) ||
        (!extra && data.value("route").toString() != "public-ipv4"))) return {};
    if (extra) {
        const auto alt = data.value("alt6").toObject();
        if (dual || data.contains("route") || !data.contains("probe") || alt.size() != 3 ||
            !publicV6(alt.value("ip").toString())) return {};
        for (const auto field : {"tcp","udp"}) {
            const int port = alt.value(field).toInt();
            if (port < 1 || port > 65535) return {};
        }
    }
    if ((only6 || dual) && (mode != "frp" || data.value("key").toString().size() < 12)) return {};
    if (dual && (data.value("route").toString() != "public-ipv4" || !publicV6(data.value("ip6").toString()))) return {};
    if (data.value("v").toInt() != 1 || (mode != "lan" && mode != "frp") ||
        (only6 ? !publicV6(host) : ip.protocol() != QAbstractSocket::IPv4Protocol) || ip.toString() != host || ip.isMulticast() ||
        ip == QHostAddress::AnyIPv4 || ip == QHostAddress::Broadcast || !secret.match(data.value("key").toString()).hasMatch()) return {};
    for (const auto field : {"tcp", "udp"}) {
        const int port = data.value(field).toInt();
        if (port < 1 || port > 65535) return {};
    }
    auto result = data.toVariantMap();
    static const QRegularExpression ticketFormat(QStringLiteral(R"(\A[a-f0-9]{64}\z)"));
    const bool hasTicket = result.contains("pair") || result.contains("cert");
    if (hasTicket && (!ticketFormat.match(result.value("pair").toString()).hasMatch() ||
                      !ticketFormat.match(result.value("cert").toString()).hasMatch())) return {};
    return result;
}

// Only ever persist routing metadata. In particular, the pairing grant, the
// certificate pin and the invitation key are not part of the saved alternatives.
inline QVariantMap invitationPaths(const QVariantMap& data)
{
    if (!data.contains("ip6") && !data.contains("alt6") && !data.contains("probe") &&
        data.value("route") != "public-ipv6") return {};
    QVariantMap routes{{"ip",data.value("ip").toString()},{"tcp",data.value("tcp").toInt()},
                       {"udp",data.value("udp").toInt()}};
    if (data.contains("probe")) routes.insert("probe",1);
    if (data.contains("route")) routes.insert("route",data.value("route").toString());
    if (data.contains("ip6")) routes.insert("ip6",data.value("ip6").toString());
    if (data.contains("alt6")) {
        const auto v6 = data.value("alt6").toMap();
        routes.insert("alt6",QVariantMap{{"ip",v6.value("ip").toString()},
            {"tcp",v6.value("tcp").toInt()},{"udp",v6.value("udp").toInt()}});
    }
    return routes;
}

inline QVariantMap invitationPath(const QVariantMap &data, bool ipv6)
{
    if (data.isEmpty()) return {};
    const bool only6 = data.value("route") == "public-ipv6";
    if (!ipv6 && only6) return {};
    if (ipv6 && !only6 && !data.contains("alt6") && !data.contains("ip6")) return {};
    const auto path = ipv6 && data.contains("alt6") ? data.value("alt6").toMap() : data;
    return {{"ip",ipv6 ? data.value("ip6",path.value("ip")) : path.value("ip")},
            {"tcp",path.value("tcp")},{"udp",path.value("udp")}};
}
