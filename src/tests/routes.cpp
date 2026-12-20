#include <winsock2.h>
#include "../host-console/nat_pmp.h"
#include "../host-console/link_health.h"
#include "../moonlight-qt/app/ipv6check.h"
#include "../moonlight-qt/app/invitation.h"
#include <cstdio>
#define REQUIRE(expr) do { if (!(expr)) {fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#expr); return 1;} } while (0)

static bool spinUntil(std::function<bool()> done, int ms=3500) {
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents,10);
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        QThread::msleep(1);
    }
    return done();
}

int main(int argc, char **argv) {
    QCoreApplication app(argc,argv);
    const QByteArray key = "sample-peer-test";
    const auto valid = [](const QJsonObject& data) {
        auto token = QJsonDocument(data).toJson(QJsonDocument::Compact)
            .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        return !decodeInvitation("ministream://connect/#"+QString::fromLatin1(token)).isEmpty();
    };
    QJsonObject data{{"v",1},{"mode","frp"},{"ip","8.8.8.8"},{"key",QString::fromLatin1(key)},
        {"tcp",36411},{"udp",36412},{"route","public-ipv4"},{"ip6","2606:4700:4700::1111"}};
    REQUIRE(valid(data));
    data.insert("probe",1);
    REQUIRE(valid(data));
    for (const auto *bad : {"127.0.0.1","0.0.0.0","198.18.0.1","10.1.0.1","100.64.2.1","169.254.0.1","192.168.1.1"}) {
        auto temp = data; temp.insert("ip",bad); REQUIRE(!valid(temp));
    }
    QJsonObject alt{{"ip",data.take("ip6")},{"tcp",14741},{"udp",14740}};
    REQUIRE(valid(data));
    data.insert("alt6",alt);
    REQUIRE(!valid(data));
    data.remove("route");
    REQUIRE(valid(data));
    for (const auto *bad : {"::","2001:db8::1","ff02::1","fc00::1","::1","::ffff:127.0.0.1","fe80::1","2606::1%2"}) {
        auto temp = alt; temp.insert("ip",bad); data.insert("alt6",temp); REQUIRE(!valid(data));
    }
    data.insert("alt6",alt);
    REQUIRE(valid(data));
    auto record = data.toVariantMap();
    record.insert("pair","temporary"); record.insert("cert","temporary");
    auto paths = invitationPaths(record);
    REQUIRE(!paths.contains("key") && !paths.contains("pair") && !paths.contains("cert"));
    REQUIRE(invitationPath(paths,false)["tcp"].toInt()==36411 && invitationPath(paths,true)["tcp"].toInt()==14741);
    REQUIRE(invitationPath(paths,true)["ip"]==alt["ip"].toString());
    REQUIRE(invitationPaths(paths)==paths);
    auto invalid = alt;
    invalid.insert("udp",65536); data.insert("alt6",invalid); REQUIRE(!valid(data));
    invalid=alt; invalid.insert("key","invalid"); data.insert("alt6",invalid); REQUIRE(!valid(data));
    data.insert("alt6",alt); data.remove("probe"); REQUIRE(!valid(data));
    data.remove("alt6"); REQUIRE(valid(data));
    data.insert("ip",alt["ip"]); data.insert("route","public-ipv6"); REQUIRE(valid(data));
    puts("PASS  v1 imports, public address validation, IPv6-only, dual stack and alternate FRP ports");

    LinkHealth history; QJsonObject peer{{"pid",123}},state,media{{"received_fps",60},{"fps",58},{"network_frame_drop_percent",4.0}};
    auto sample=[&](int tick) {
        state["updated_unix_ms"]=tick*1000; state["connected_seconds"]=tick;
        peer["updated_unix_ms"]=tick*1000;
        return history.update(true,state,peer,media);
    };
    sample(1); sample(2); REQUIRE(sample(2).summary.contains("2 次"));
    REQUIRE(sample(3).advice.contains("降低码率"));
    media["network_frame_drop_percent"]=0;
    for(int i=4;i<70;i++) sample(i);
    REQUIRE(sample(70).advice.contains("没有持续异常"));
    peer["pid"]=124; REQUIRE(sample(71).summary.contains("1 次"));
    state["transport"]="tcp_fallback"; REQUIRE(sample(72).summary.contains("TCP"));
    REQUIRE(history.update(false,{}, {}, {}).summary.contains("等待设备连接"));
    puts("PASS  session reset, 60s expiry, duplicate reports and fallback advice");

    QUdpSocket router;
    router.setProxy(QNetworkProxy::NoProxy);
    REQUIRE(router.bind(QHostAddress::LocalHost,5351,QUdpSocket::DontShareAddress));
    NetworkProbe::Path path;
    path.local = path.gateway = QHostAddress(QHostAddress::LocalHost);
    for (const auto &iface: QNetworkInterface::allInterfaces())
        for(const auto &entry:iface.addressEntries()) if (entry.ip()==path.local) path.index=iface.index();
    REQUIRE(path.index!=0);
    const QHostAddress wan("8.8.8.8");
    QList<int> ops;
    bool wrongPort=false, denied=false, validRequest=true, silent=false;
    QObject::connect(&router,&QUdpSocket::readyRead,[&] {
        while(router.hasPendingDatagrams()) {
            auto packet=router.receiveDatagram(64);
            auto b=packet.data();
            if(b.size()<2) {validRequest=false; continue;}
            int op=quint8(b[1]);
            ops.append(op);
            if(silent) continue;
            QByteArray reply(op ? 16:12,0);
            reply[1]=char(128+op);
            if (!op) {
                validRequest &= b.size()==2;
                qToBigEndian<quint32>(wan.toIPv4Address(),reply.data()+8);
            } else {
                const quint16 port=op==2?14741:14740;
                validRequest &= (op==1 || op==2) && b.size()==12 &&
                    qFromBigEndian<quint16>(b.constData()+4)==port &&
                    qFromBigEndian<quint16>(b.constData()+6)==port &&
                    qFromBigEndian<quint32>(b.constData()+8)==300;
                if (denied) reply[3]=2;
                qToBigEndian<quint16>(port,reply.data()+8);
                qToBigEndian<quint16>(port+(wrongPort?1:0),reply.data()+10);
                qToBigEndian<quint32>(op==1?120:300,reply.data()+12);
            }
            router.writeDatagram(reply,packet.senderAddress(),packet.senderPort());
        }
    });
    NatPmp::Result result; int replies=0;
    const auto done=[&](NatPmp::Result r){result=r; ++replies;};
    NatPmp::inspect(&app,path,done);
    REQUIRE(spinUntil([&]{return replies==1;}) && result.wan==wan && result.renewalSeconds==0 && ops==QList<int>({0}));
    ops.clear();
    NatPmp::map(&app,path,wan,14741,14740,done);
    REQUIRE(spinUntil([&]{return replies==2;}) && result.renewalSeconds==60 && result.problem.isEmpty() && ops==QList<int>({0,2,1}));
    ops.clear();
    NatPmp::map(&app,path,QHostAddress("1.1.1.1"),14741,14740,done);
    REQUIRE(spinUntil([&]{return replies==3;}) && !result.problem.isEmpty() && ops==QList<int>({0}));
    ops.clear();wrongPort=true;
    NatPmp::map(&app,path,wan,14741,14740,done);
    REQUIRE(spinUntil([&]{return replies==4;}) && !result.problem.isEmpty() && result.renewalSeconds==0 && ops==QList<int>({0,2}));
    ops.clear();wrongPort=false;denied=true;
    NatPmp::map(&app,path,wan,14741,14740,done);
    REQUIRE(spinUntil([&]{return replies==5;}) && !result.problem.isEmpty() && ops==QList<int>({0,2}));
    ops.clear();silent=true;
    NatPmp::inspect(&app,path,done);
    REQUIRE(spinUntil([&]{return replies==6;}) && !result.problem.isEmpty() && ops==QList<int>({0,0,0}));
    REQUIRE(validRequest);
    puts("PASS  mock NAT-PMP discovery only, both mappings, short lease, WAN mismatch, wrong port, refusal and timeout");

    QVariantMap a,b;
    checkPeerPath(&app,QHostAddress::LocalHost,36411,36412,key,true,[&](QVariantMap v){a=v;});
    checkPeerPath(&app,QHostAddress::LocalHostIPv6,36411,36412,key,true,[&](QVariantMap v){b=v;});
    REQUIRE(spinUntil([&]{return !a.isEmpty()&&!b.isEmpty();}));
    for(const auto &r:{a,b}) {
        printf("Dual stack: TCP=%d UDP=%d/3 median=%d ms\n",r["tcpOk"].toBool(),r["received"].toInt(),r["ms"].toInt());
        REQUIRE(r["ready"].toBool() && r["received"].toInt()==3 && r["ms"].toInt()>=0);
    }
    a.clear(); b.clear();
    QVariantMap legacy;
    bool called=false;
    auto *cancel=new QObject;
    checkPeerPath(cancel,QHostAddress::LocalHost,36411,36412,key,true,[&](QVariantMap){called=true;});
    delete cancel;
    checkPeerPath(&app,QHostAddress::LocalHost,36411,36412,"incorrect-pass",true,[&](QVariantMap v){a=v;});
    checkPeerPath(&app,QHostAddress::LocalHostIPv6,36411,36413,key,true,[&](QVariantMap v){b=v;});
    checkPeerPath(&app,QHostAddress::LocalHost,36411,36412,key,false,[&](QVariantMap v){legacy=v;});
    REQUIRE(spinUntil([&]{return !a.isEmpty()&&!b.isEmpty()&&!legacy.isEmpty();}));
    for(const auto &r:{a,b}) REQUIRE(!r["ready"].toBool() && r["tcpOk"].toBool() && !r["udpOk"].toBool());
    REQUIRE(legacy["ready"].toBool() && !legacy["checked"].toBool() && !called);
    puts("PASS  live relay on both loopback families, incorrect key, missing UDP, cancellation and legacy TCP");
    return 0;
}
