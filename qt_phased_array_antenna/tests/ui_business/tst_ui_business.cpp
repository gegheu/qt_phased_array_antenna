#include <QtTest>
#include <QTcpServer>
#include <QNetworkDatagram>
#include "UiBusinessProtocol.h"
#include "CommManager.h"
#include "ProtocolFactory.h"
#include "template/LineProtocol.h"
#include "Udp.h"
#include "Tcp.h"
#include <cstring>

using P=UiBusinessProtocol;
namespace {
QByteArray hex(const char* value){return QByteArray::fromHex(value);}
void put(QByteArray& bytes,int pos,quint64 value,int size){for(int i=size-1;i>=0;--i){bytes[pos+i]=char(value);value>>=8;}}
void f32(QByteArray& bytes,int pos,float value){quint32 bits;std::memcpy(&bits,&value,4);put(bytes,pos,bits,4);}
void f64(QByteArray& bytes,int pos,double value){quint64 bits;std::memcpy(&bits,&value,8);put(bytes,pos,bits,8);}
// Independent peer fixture: assemble bytes from the draft, never call production framing.
QByteArray peer(P::Shell shell,quint8 cmd,const QByteArray& body,bool down=false){
    QByteArray raw;
    if(shell==P::Shell::Standard){raw.resize(2);put(raw,0,body.size()+1,2);raw+=char(cmd);raw+=body;
        unsigned sum=cmd;for(char c:body)sum+=quint8(c);raw+=char(sum);QByteArray escaped=hex("7e");
        for(char c:raw){if(quint8(c)==0x7E)escaped+=hex("7d5e");else if(quint8(c)==0x7D)escaped+=hex("7d5d");else escaped+=c;}return escaped+hex("7e");}
    raw=QByteArray(3,0);raw[0]=char(cmd);put(raw,1,body.size()+4,2);raw+=body;
    unsigned sum=0;for(char c:raw)sum+=quint8(c);return (down?hex("eb90"):hex("aa55"))+raw+char(sum)+hex("146f");
}
QByteArray body(quint8 page,const QByteArray& tlvs,quint16 seq=1){QByteArray b(3,0);put(b,0,seq,2);b[2]=char(page);return b+tlvs;}
QByteArray tlv(quint8 key,const QByteArray& value){return QByteArray(1,char(key))+char(value.size())+value;}
struct Spec{int page,key,size,mask,idMax;};
const Spec specs[]={{1,0xA0,63,4,0},{2,0xA0,146,2,0},{4,0xA0,114,4,0},{5,0xA0,58,2,0},{6,0xA0,2,1,0},
    {7,0xA0,24,2,0},{7,0xA1,20,1,8},{7,0xA2,10,1,12},{7,0xA3,10,1,8},
    {8,0xA0,19,1,8},{8,0xA1,15,1,8},{8,0xA2,14,1,8},{8,0xA3,33,1,0},{8,0xA4,17,1,0},
    {9,0xA0,7,1,0},{9,0xA1,21,1,0},{9,0xA2,33,1,0}};
QByteArray record(const Spec& spec,int id=1){QByteArray v(spec.size,0);if(spec.idMax)v[0]=char(id);
    for(int i=0;i<spec.mask;++i)v[(spec.idMax?1:0)+i]=char(0xFF);return v;}
class Source:public ICommunication {
public:bool opened=false, shortWrite=false;QList<QByteArray> sent;
    Source(const QString& id):ICommunication(id){}
    void portConnect(const QVariantList&)override{opened=true;emit connectStatus(instanceId(),true,{});}
    bool isConnected()const override{return opened;}
    void input(const QByteArray& bytes){emit dataReceived(instanceId(),bytes);}
protected:
    qint64 writeData(const QByteArray& bytes) override {
        const auto count = bytes.size() - int(shortWrite);
        sent.append(bytes.left(count));
        return count;
    }
    QIODevice* getDevice()override{return nullptr;}
    void doDisconnect()override{opened=false;emit connectStatus(instanceId(),false,{});}
};
}
class UiBusinessTest:public QObject {
    Q_OBJECT
private slots:
    void initTestCase(){qRegisterMetaType<DeviceData::DisplaySnapshot>();}
    void shells_data(){QTest::addColumn<int>("kind");QTest::newRow("standard")<<0;QTest::newRow("custom")<<1;}
    void draftVectors_data(){shells_data();}
    void draftVectors(){
        QFETCH(int,kind);const auto shell=P::Shell(kind);P protocol(shell);
        QCOMPARE(protocol.buildCommand({},{{"command",0x82},{"page",1}}),kind?hex("eb908200070001018b146f"):hex("7e000482000101847e"));
        const auto request=protocol.buildCommand(hex("0101"),{{"page",5},{"key",1}});
        QCOMPARE(request,kind?hex("eb9080000b0002050102010197146f"):hex("7e000880000205010201018c7e"));
        QSignalSpy results(&protocol,&P::operationResult);
        protocol.parseResponse(kind?hex("aa5581000a000205010120b4146f"):hex("7e000781000205010120aa7e"));
        QCOMPARE(results.size(),1);QCOMPARE(results[0][3].toUInt(),0x20u);
        if(!kind){for(int i=3;i<126;++i){protocol.buildCommand({},{{"command",0x82},{"page",1}});protocol.cancelRequest(protocol.lastSequence());}
            QCOMPARE(protocol.buildCommand(hex("0101"),{{"page",5},{"key",1}}),hex("7e000880007d5e0501020101087e"));}
    }
    void operationRegistry(){
        const QVariantMap all{{"direction",1},{"frequency_hz",QVariant::fromValue(quint64(9007199254740993ULL))},
            {"selection",63},{"outputs",0},{"antenna",1},{"beam",8},{"subarray",12},{"channel",8},
            {"action",0},{"code",65535},{"table",255},{"value",0},{"azimuth_deg",-1.25},{"elevation_deg",2.5},
            {"type",1},{"enabled",1},{"name",QString::fromUtf8("卫星")},{"longitude_deg",116.25},{"latitude_deg",-39.5},
            {"altitude_km",35786.0},{"mode",1},{"up_frequency_hz",QVariant::fromValue(quint64(9007199254740993ULL))},
            {"down_frequency_hz",0},{"period_ms",1000},{"capture_hz",2.5},{"symbol_rate_bd",10.0},{"search_hz",20.0},{"rolloff",0.35}};
        struct Op{int page,key,size;};const Op operations[]={{3,1,9},{5,1,2},{6,1,6},{6,2,7},{6,3,6},{6,4,4},{6,5,5},{6,6,3},{6,7,6},{6,8,4},
            {6,9,18},{7,1,18},{7,2,6},{8,1,88},{8,2,3},{8,3,17},{9,1,1},{9,2,1},{9,3,4},{9,4,20},{9,5,32}};
        for(auto op:operations){QString error;const auto value=P::operationValue(op.page,op.key,all,&error);QVERIFY2(error.isEmpty(),qPrintable(error));QCOMPARE(value.size(),op.size);}
        QCOMPARE(P::operationValue(3,1,all),hex("010020000000000001"));
        QCOMPARE(P::operationValue(5,1,{{"selection",0},{"outputs",0}}),hex("0000"));
        QCOMPARE(P::operationValue(8,3,all),hex("0800200000000000010000000000000000"));
        auto invalid=all;invalid["beam"]=0;QString error;QVERIFY(P::operationValue(7,1,invalid,&error).isEmpty());QVERIFY(!error.isEmpty());
        invalid=all;invalid["antenna"]=2;QVERIFY(P::operationValue(6,1,invalid,&error).isEmpty());
        invalid["subarray"]=14;QCOMPARE(P::operationValue(6,9,invalid,&error).size(),18); // Whole-beam steering ignores subarray.
        invalid=all;invalid["name"]=QString::fromUtf8("星").repeated(22);QVERIFY(P::operationValue(8,1,invalid,&error).isEmpty());
        invalid=all;invalid["period_ms"]="-1";QVERIFY(P::operationValue(9,3,invalid,&error).isEmpty());
        QVERIFY(P::operationValue(1,1,all,&error).isEmpty());
    }
    void everyRecord_data(){shells_data();}
    void everyRecord(){
        QFETCH(int,kind);const auto shell=P::Shell(kind);P protocol(shell);QSignalSpy snapshots(&protocol,&P::snapshotReady),acks(&protocol,&P::responseReady),errors(&protocol,&P::protocolError);
        for(auto spec:specs){auto v=record(spec,spec.idMax?spec.idMax:1);protocol.parseResponse(peer(shell,0x84,body(spec.page,tlv(spec.key,v))));}
        QCOMPARE(errors.size(),0);QCOMPARE(snapshots.size(),17);QCOMPARE(acks.size(),17);
        const auto& s=protocol.state();QVERIFY(s.home && s.leo && s.navigation && s.power && s.antenna && s.wave && s.high_orbit && s.high_orbit_calculated && s.signal_receiver);
        QVERIFY(s.power->channels[0].voltage_v.has_value());QCOMPARE(*s.power->channels[0].voltage_v,0.f);
        QVERIFY(s.wave->beams[7].frequency.has_value());QVERIFY(s.wave->rx_state[11][7].has_value());QVERIFY(s.wave->tx_state[7][7].has_value());
        QVERIFY(s.high_orbit->if_channels[7].up_frequency_hz.has_value());QVERIFY(s.high_orbit->rx_beams[7].off_axis_deg.has_value());QVERIFY(s.high_orbit->tx_beams[7].off_axis_deg.has_value());
        QByteArray wave,orbit;
        for(auto spec:specs)if(spec.page==7 || spec.page==8){for(int id=1;id<=(spec.idMax?spec.idMax:1);++id)(spec.page==7?wave:orbit)+=tlv(spec.key,record(spec,id));}
        QCOMPARE(body(7,wave).size(),445);QCOMPARE(body(8,orbit).size(),489);
        protocol.parseResponse(peer(shell,0x84,body(7,wave)));protocol.parseResponse(peer(shell,0x84,body(8,orbit)));QCOMPARE(errors.size(),0);
    }
    void navigationAndUnits(){
        P protocol(P::Shell::Standard);auto nav=record(specs[2]);
        put(nav,7,300,2);f32(nav,33,1.25f);f32(nav,37,-2.5f);f32(nav,41,3.75f);f64(nav,49,116.25);f64(nav,57,-39.5);
        put(nav,77,9007199254740993ULL,8);put(nav,85,quint64(qint64(-1000)),8);put(nav,93,123456789,4);put(nav,97,quint32(qint32(-1234)),4);
        nav[101]=char(0xFE);put(nav,102,0x12345678,4);f32(nav,106,-12.5f);f32(nav,110,0.125f);
        protocol.parseResponse(peer(P::Shell::Standard,0x84,body(4,tlv(0xA0,nav))));const auto& n=*protocol.state().navigation;
        QCOMPARE(*n.satellite_count,quint16(300));QCOMPARE(*n.velocity_nue_mps[1],-2.5f);QCOMPARE(*n.longitude_deg,116.25);QCOMPARE(*n.latitude_deg,-39.5);
        QCOMPARE(*n.navigation_time_ms,std::uint64_t(9007199254740993ULL));QCOMPARE(*n.utc_unix_ms,std::int64_t(-1000));QCOMPARE(*n.heave_mm,-1234);QCOMPARE(*n.work_mode,quint8(0xFE));QCOMPARE(*n.temperature_c,-12.5f);
        auto beam=record(specs[6],8);f64(beam,11,19500000000.0);protocol.parseResponse(peer(P::Shell::Standard,0x84,body(7,tlv(0xA1,beam))));QCOMPARE(*protocol.state().wave->beams[7].frequency,19500.0);
        auto beacon=record(specs[15]);f64(beacon,1,1234567890.0);f64(beacon,9,250.0);protocol.parseResponse(peer(P::Shell::Standard,0x84,body(9,tlv(0xA1,beacon))));
        QCOMPARE(*protocol.state().signal_receiver->beacon.frequency,1234.56789);QCOMPARE(*protocol.state().signal_receiver->beacon.capture_range,250.0);
    }
    void transactionalMasksAndBounds_data(){shells_data();}
    void transactionalMasksAndBounds(){
        QFETCH(int,kind);const auto shell=P::Shell(kind);P protocol(shell);QSignalSpy acks(&protocol,&P::responseReady);
        auto power=record(specs[3]);f32(power,2,12.5f);protocol.parseResponse(peer(shell,0x84,body(5,tlv(0xA0,power))));QCOMPARE(acks.size(),1);
        auto changed=power;f32(changed,2,99.f);protocol.parseResponse(peer(shell,0x84,body(5,tlv(0xA0,changed)+hex("a00201"))));
        QCOMPARE(*protocol.state().power->channels[0].voltage_v,12.5f);QCOMPARE(acks.size(),1);
        protocol.parseResponse(peer(shell,0x84,body(5,tlv(0xEF,hex("7e7daa55146f"))+tlv(0xA0,changed))));QCOMPARE(*protocol.state().power->channels[0].voltage_v,99.f);
        changed[0]=0;changed[1]=0;protocol.parseResponse(peer(shell,0x84,body(5,tlv(0xA0,changed))));QVERIFY(!protocol.state().power->channels[0].voltage_v);
        changed=power;put(changed,2,0x7FC00000,4);protocol.parseResponse(peer(shell,0x84,body(5,tlv(0xA0,changed))));QVERIFY(!protocol.state().power->channels[0].voltage_v);
        for(auto spec:specs){if(spec.idMax){for(int id:{0,spec.idMax+1}){const int before=acks.size();protocol.parseResponse(peer(shell,0x84,body(spec.page,tlv(spec.key,record(spec,id)))));QCOMPARE(acks.size(),before);}}
            const int before=acks.size();protocol.parseResponse(peer(shell,0x84,body(spec.page,tlv(spec.key,QByteArray(spec.size-1,0)))));QCOMPARE(acks.size(),before);}
    }
    void streamAndCorruption_data(){shells_data();}
    void streamAndCorruption(){
        QFETCH(int,kind);const auto shell=P::Shell(kind);P protocol(shell);QSignalSpy snapshots(&protocol,&P::snapshotReady),acks(&protocol,&P::responseReady);
        auto v=record(specs[1]);v.replace(42,6,hex("7e7daa55146f"));const auto wire=peer(shell,0x84,body(2,tlv(0xA0,v),0x7E7D));
        for(int split=1;split<wire.size();++split){protocol.parseResponse(wire.left(split));protocol.parseResponse(wire.mid(split));}
        QCOMPARE(snapshots.size(),wire.size()-1);QCOMPARE(acks.last()[0].toByteArray(),peer(shell,0x85,hex("7e7d0220"),true));
        const int before=snapshots.size();protocol.parseResponse(wire+wire);QCOMPARE(snapshots.size(),before+2);
        auto broken=wire;broken[broken.size()-3]=char(quint8(broken[broken.size()-3])^1);protocol.parseResponse(broken);QCOMPARE(snapshots.size(),before+2);
        protocol.parseResponse(QByteArray(3000,char(0xAA)));protocol.parseResponse(wire);QCOMPARE(snapshots.size(),before+3);
        protocol.parseDatagram(wire.left(5));protocol.parseDatagram(wire.mid(5));QCOMPARE(snapshots.size(),before+3);
        protocol.parseDatagram(wire);QCOMPARE(snapshots.size(),before+4);
        if(!kind){protocol.parseResponse(hex("7e000483007d007e"));QCOMPARE(snapshots.size(),before+4);}
        else {protocol.parseResponse(peer(shell,0x84,body(2,tlv(0xA0,v)),true));QCOMPARE(snapshots.size(),before+4);}
    }
    void requestAssociationAndTimeout_data(){shells_data();}
    void maximumBodyAndMalformedHeaders_data(){shells_data();}
    void maximumBodyAndMalformedHeaders(){
        QFETCH(int,kind);const auto shell=P::Shell(kind);P protocol(shell);QSignalSpy acks(&protocol,&P::responseReady);
        const auto maximum=body(5,tlv(0xEE,QByteArray(255,char(0x7E)))+tlv(0xEF,QByteArray(250,char(0x7D))));
        QCOMPARE(maximum.size(),512);protocol.parseResponse(peer(shell,0x84,maximum));QCOMPARE(acks.size(),1);
        protocol.parseResponse(peer(shell,0x84,maximum+char(0)));QCOMPARE(acks.size(),1);
        QVERIFY(P::frame(shell,0x84,maximum+char(0)).isEmpty());
        auto zero=maximum;zero[0]=0;zero[1]=0;protocol.parseResponse(peer(shell,0x84,zero));QCOMPARE(acks.size(),1);
        auto wrong=peer(shell,0x84,maximum);wrong[kind?3:1]=char(0xFF);wrong[kind?4:2]=char(0xFF);
        protocol.parseResponse(wrong);QCOMPARE(acks.size(),1);
        protocol.parseResponse(peer(shell,0x84,maximum));QCOMPARE(acks.size(),2);
    }
    void requestAssociationAndTimeout(){
        QFETCH(int,kind);const auto shell=P::Shell(kind);P protocol(shell);QSignalSpy results(&protocol,&P::operationResult),lost(&protocol,&P::requestUnconfirmed),acks(&protocol,&P::responseReady);
        QVERIFY(!protocol.buildCommand(hex("01010101"),{{"page",6},{"key",4}}).isEmpty());
        QVERIFY(protocol.buildCommand(hex("0101"),{{"page",5},{"key",1}}).isEmpty());
        protocol.parseResponse(peer(shell,0x81,body(6,hex("040120"),2)));QCOMPARE(results.size(),0);
        protocol.parseResponse(peer(shell,0x81,body(6,hex("060120"))));QCOMPARE(results.size(),0);
        protocol.parseResponse(peer(shell,0x81,body(6,hex("040124"))));QCOMPARE(results.size(),1);
        protocol.parseResponse(peer(shell,0x81,body(6,hex("0403201234"))));QCOMPARE(results.size(),2);QCOMPARE(results.last()[4].toByteArray(),hex("1234"));
        QVERIFY(!protocol.buildCommand(hex("0101"),{{"page",5},{"key",1}}).isEmpty());protocol.expireRequests(0);QCOMPARE(lost.size(),1);QCOMPARE(acks.size(),0);
        QVERIFY(!protocol.buildCommand({},{{"page",3},{"command",0x82}}).isEmpty());auto seq=protocol.lastSequence();
        protocol.parseResponse(peer(shell,0x83,body(3,{},seq)));protocol.expireRequests(0);QCOMPARE(lost.size(),1);
        protocol.buildCommand(hex("a0"),{{"page",9},{"command",0x82}});seq=protocol.lastSequence();
        protocol.parseResponse(peer(shell,0x81,body(9,hex("a00128"),seq)));QCOMPARE(results.size(),3);protocol.expireRequests(0);QCOMPARE(lost.size(),1);
    }
    void idleTimerAndNestedResponse() {
        P protocol(P::Shell::Standard);
        auto* timer = protocol.findChild<QTimer*>();
        QVERIFY(timer && !timer->isActive());
        protocol.buildCommand({}, {{"command", 0x82}, {"page", 3}});
        QVERIFY(timer->isActive());
        protocol.cancelRequest(protocol.lastSequence());
        QVERIFY(!timer->isActive());

        protocol.buildCommand(hex("0101"), {{"page", 5}, {"key", 1}});
        int responses = 0;
        connect(&protocol, &P::operationResult, this, [&] {
            if (++responses == 1) {
                protocol.buildCommand(hex("0101"), {{"page", 5}, {"key", 1}});
                protocol.parseResponse(peer(P::Shell::Standard, 0x81,
                    body(5, hex("010120"), protocol.lastSequence())));
            }
        });
        QSignalSpy errors(&protocol, &P::protocolError);
        protocol.parseResponse(peer(P::Shell::Standard, 0x81,
            body(5, hex("010120"), protocol.lastSequence())));
        QCOMPARE(responses, 2);
        QCOMPARE(errors.size(), 0);
        QVERIFY(!timer->isActive());
        protocol.buildCommand({}, {{"command", 0x82}, {"page", 1}});
        protocol.reset();
        QVERIFY(!timer->isActive());
    }

    void sequenceWrapAndIsolation(){
        P first(P::Shell::Standard),second(P::Shell::Standard);first.buildCommand(hex("0101"),{{"page",5},{"key",1}});
        for(int i=2;i<=65535;++i){QVERIFY(!first.buildCommand({},{{"command",0x82},{"page",3}}).isEmpty());QCOMPARE(first.lastSequence(),quint16(i));first.cancelRequest(first.lastSequence());}
        first.buildCommand({},{{"command",0x82},{"page",3}});QCOMPARE(first.lastSequence(),quint16(2));
        first.parseResponse(peer(P::Shell::Standard,0x84,body(5,tlv(0xA0,record(specs[3])))));QVERIFY(first.state().power);QVERIFY(!second.state().power);
        QSignalSpy cleared(&first,&P::snapshotReady);first.reset();QVERIFY(!first.state().power);
        const auto s=qvariant_cast<DeviceData::DisplaySnapshot>(cleared.last()[0]);QVERIFY(s.power);QVERIFY(!s.power->channels[0].voltage_v);
    }
    void registeredProtocol() {
        auto& manager = CommunicationManager::instance();
        Source a("line1"), b("line2");
        manager.addDevice("line1", &a);
        manager.addDevice("line2", &b);
        const auto before = ProtocolFactory::protocols().size();
        QVERIFY(ProtocolFactory::registerProtocol<LineProtocol>("line-v2", "Line test"));
        QVERIFY(!ProtocolFactory::registerProtocol<LineProtocol>(" LINE-V2 "));
        QVERIFY(!ProtocolFactory::registerProtocol<LineProtocol>("standard"));
        QVERIFY(!ProtocolFactory::registerProtocol<LineProtocol>("bad id"));
        QCOMPARE(ProtocolFactory::protocols().size(), before + 1);

        QString error;
        QVERIFY(manager.configureUiProtocol(" LINE-V2 ", {{9, "line1"}}, &error));
        auto* first = manager.businessProtocol("line1");
        QVERIFY(first);
        QCOMPARE(manager.uiProtocolId(), QString("line-v2"));
        QVERIFY(!manager.configureUiProtocol("missing", {{9, "line1"}}, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!manager.configureUiProtocol("custom", {{9, "missing"}}, &error));
        QCOMPARE(manager.businessProtocol("line1"), first);
        auto* second = ProtocolFactory::create("line-v2", &b);
        connect(&b, &ICommunication::dataReceived, second,
                [second](const QString&, const QByteArray& bytes) { second->parseResponse(bytes); });
        QVERIFY(second && first != second);
        QSignalSpy reports(first, &IBusinessProtocol::snapshotReady);
        QSignalSpy other(second, &IBusinessProtocol::snapshotReady);

        a.portConnect({});
        QVERIFY(!manager.configureUiProtocol("standard", {{9, "line2"}}, &error));
        QVERIFY(!manager.configureUiProtocol({}, {}, &error));
        QCOMPARE(manager.uiDevice(9), QString("line1"));
        QCOMPARE(manager.sendUiQuery(9), qint64(8));
        QCOMPARE(a.sent.last(), QByteArray("PERIOD?\n"));
        QCOMPARE(manager.sendUiOperation(9, 3, {{"period_ms", "500"}}), qint64(8));
        QCOMPARE(a.sent.last(), QByteArray("SET 500\n"));
        QVERIFY(manager.sendUiOperation(9, 3, {{"period_ms", 0}}, &error) < 0);
        QVERIFY(manager.sendFrame("line1", hex("7e000182827e"), &error) < 0);
        QCOMPARE(a.sent.size(), 2);
        a.input("PER");
        b.input("IOD 500\n");
        QCOMPARE(other.count(), 0);
        a.input("IOD 100\nPERIOD 500\n");
        QCOMPARE(reports.size(), 2);
        auto state = qvariant_cast<DeviceData::DisplaySnapshot>(reports.last().first());
        QCOMPARE(state.signal_receiver->report_period.value(), 500u);
        a.input("PER");
        a.disconnect();
        QCOMPARE(reports.size(), 3);
        a.input("IOD 500\n");
        QCOMPARE(reports.size(), 3);
        second->parseDatagram("PER");
        second->parseDatagram("IOD 33\n");
        QCOMPARE(other.size(), 0);
        second->parseDatagram("PERIOD 33\n");
        QCOMPARE(other.size(), 1);
        b.portConnect({});
        QVERIFY(!manager.configureUiProtocol("custom", {{9, "line2"}}, &error));
        QCOMPARE(manager.businessProtocol("line1"), first);
        b.disconnect();
        QVERIFY(manager.configureUiProtocol("custom", {{9, "line2"}}, &error));
        QCOMPARE(manager.uiDevice(9), QString("line2"));
        QVERIFY(!manager.businessProtocol("line1"));
        QCOMPARE(manager.getUiProtocol("line2")->shell(), P::Shell::Custom);
        QVERIFY(manager.configureUiProtocol({}, {}, &error));
        QVERIFY(manager.uiDevice(9).isEmpty());
    }

    void independentSerialRoutes() {
        auto& manager = CommunicationManager::instance();
        Source power("Power"), wave("Wave"), leo("LEO");
        manager.addDevice("Power", &power);
        manager.addDevice("Wave", &wave);
        manager.addDevice("LEO", &leo);
        UiPorts routes{{5, "Power"}, {7, "Wave"}};
        QString error;
        QVERIFY(manager.configureUiProtocol("standard", routes, &error));
        auto* first = manager.getUiProtocol("Power");
        auto* second = manager.getUiProtocol("Wave");
        QVERIFY(first && second && first != second);
        QVERIFY(!manager.configureUiProtocol("standard", {{5, "Wave"}}, &error));
        QCOMPARE(manager.getUiProtocol("Power"), first);
        power.portConnect({});
        wave.portConnect({});
        QVERIFY(manager.sendUiQuery(5) > 0);
        QVERIFY(manager.sendUiQuery(7) > 0);
        QCOMPARE(power.sent.size(), 1);
        QCOMPARE(wave.sent.size(), 1);
        QCOMPARE(first->lastSequence(), second->lastSequence());
        QVERIFY(power.sent.first().startsWith(char(0x7E)));
        QVERIFY(wave.sent.first().startsWith(char(0x7E)));
        QVERIFY(manager.sendUiQuery(2) < 0);

        const auto a = peer(P::Shell::Standard, 0x84, body(5, tlv(0xA0, record(specs[3]))));
        const auto b = peer(P::Shell::Standard, 0x84, body(7, tlv(0xA0, QByteArray(24, 0))));
        const auto wrongPage = peer(P::Shell::Standard, 0x84, body(5, tlv(0xA0, record(specs[3]))));
        wave.input(wrongPage);
        QVERIFY(!second->state().power);
        QCOMPARE(wave.sent.size(), 1); // No acknowledgement for another page.
        power.input(a.left(4));
        wave.input(b.left(5));
        routes.insert(2, "LEO");
        QVERIFY(manager.configureUiProtocol("standard", routes, &error));
        QCOMPARE(manager.getUiProtocol("Power"), first);
        QCOMPARE(manager.getUiProtocol("Wave"), second);
        QVERIFY(!manager.configureUiProtocol("custom", routes, &error));
        QVERIFY(error.contains("Power"));
        QCOMPARE(manager.uiProtocolId(), QString("standard"));
        wave.input(b.mid(5));
        QCOMPARE(wave.sent.size(), 2);
        QVERIFY(second->state().wave);
        QVERIFY(!first->state().power);
        wave.disconnect();
        QVERIFY(!second->state().wave);
        QVERIFY(!manager.configureUiProtocol("custom", routes, &error));
        QCOMPARE(manager.getUiProtocol("Wave"), second);
        QCOMPARE(manager.getUiProtocol("Power"), first);
        power.input(a.mid(4));
        QCOMPARE(power.sent.size(), 2);
        QVERIFY(first->state().power);
        QSignalSpy unconfirmed(first, &IBusinessProtocol::requestUnconfirmed);
        first->expireRequests(0);
        QCOMPARE(unconfirmed.size(), 1);
        routes.remove(7);
        QVERIFY(manager.configureUiProtocol("standard", routes, &error));
        QVERIFY(!manager.businessProtocol("Wave"));
        QVERIFY(manager.sendUiOperation(5, 1, {{"selection", 1}, {"outputs", 1}}) > 0);
        QCOMPARE(power.sent.size(), 3);
        QCOMPARE(wave.sent.size(), 2);
        QVERIFY(leo.sent.isEmpty());
        power.disconnect();
        routes.insert(7, "Wave");
        QVERIFY(manager.configureUiProtocol("custom", routes, &error));
        for (const auto& id : routes)
            QCOMPARE(manager.getUiProtocol(id)->shell(), P::Shell::Custom);
        power.portConnect({});
        wave.portConnect({});
        QVERIFY(manager.sendUiQuery(5) > 0);
        QVERIFY(manager.sendUiQuery(7) > 0);
        QVERIFY(power.sent.last().startsWith(hex("eb90")));
        QVERIFY(wave.sent.last().startsWith(hex("eb90")));
    }

    void incompleteWriteCancelsRequest() {
        auto& manager = CommunicationManager::instance();
        Source source("SHORT");
        manager.addDevice("SHORT", &source);
        QVERIFY(manager.configureUiProtocol("standard", {{9, "SHORT"}}));
        source.portConnect({});
        auto* protocol = manager.getUiProtocol("SHORT");
        QSignalSpy unconfirmed(protocol, &IBusinessProtocol::requestUnconfirmed);
        source.shortWrite = true;
        QString error;
        QVERIFY(manager.sendUiQuery(9, {}, &error) < 0);
        QVERIFY(!error.isEmpty());
        protocol->expireRequests(0);
        QCOMPARE(unconfirmed.count(), 0);
        source.shortWrite = false;
        QVERIFY(manager.sendUiQuery(9, {}, &error) > 0);
        QVERIFY(error.isEmpty());
        protocol->expireRequests(0);
        QCOMPARE(unconfirmed.count(), 1);
    }

    void managerStreamAndSwitch(){
        auto& manager=CommunicationManager::instance();Source source("UI_FIXTURE");manager.addDevice("UI_FIXTURE",&source);
        QVERIFY(manager.configureUiProtocol("custom", {{5, "UI_FIXTURE"}}));source.portConnect({});
        QVERIFY(!manager.configureUiProtocol("standard", {{5, "UI_FIXTURE"}}));QSignalSpy snapshots(&manager,&CommunicationManager::uiSnapshot);
        QString error;QVERIFY(manager.sendUiOperation(5,1,{{"selection",1},{"outputs",1}},&error)>0);QCOMPARE(source.sent.last(),hex("eb9080000b0001050102010196146f"));
        const auto report=peer(P::Shell::Custom,0x84,body(5,tlv(0xA0,record(specs[3]))));source.input(report.left(3));source.input(report.mid(3));QCOMPARE(snapshots.size(),1);
        QCOMPARE(source.sent.last(),peer(P::Shell::Custom,0x85,hex("00010520"),true));source.disconnect();QVERIFY(!manager.getUiProtocol("UI_FIXTURE")->state().power);
        QVERIFY(manager.configureUiProtocol("standard", {{5, "UI_FIXTURE"}}));QVERIFY(!manager.getUiProtocol("UI_FIXTURE")->state().power);
    }
    void networkTransports_data(){shells_data();}
    void networkTransports(){
        QFETCH(int,kind);const auto shell=P::Shell(kind);auto& manager=CommunicationManager::instance();
        QUdpSocket peerSocket;QVERIFY(peerSocket.bind(QHostAddress(QHostAddress::LocalHost),quint16(0)));
        Udp udp("UI_UDP");manager.addDevice("UI_UDP",&udp);QVERIFY(manager.configureUiProtocol(kind ? "custom" : "standard", {{5, "UI_UDP"}}));
        udp.portConnect({"127.0.0.1",0,"127.0.0.1",peerSocket.localPort()});QVERIFY(udp.isConnected());QSignalSpy snapshots(&manager,&CommunicationManager::uiSnapshot);
        const auto report=peer(shell,0x84,body(5,tlv(0xA0,record(specs[3]))));
        peerSocket.writeDatagram(report.left(5),QHostAddress::LocalHost,udp.localPort());peerSocket.writeDatagram(report.mid(5),QHostAddress::LocalHost,udp.localPort());QTest::qWait(20);QCOMPARE(snapshots.size(),0);
        peerSocket.writeDatagram(report,QHostAddress::LocalHost,udp.localPort());QTRY_COMPARE(snapshots.size(),1);QTRY_VERIFY(peerSocket.hasPendingDatagrams());QCOMPARE(peerSocket.receiveDatagram().data(),peer(shell,0x85,hex("00010520"),true));udp.disconnect();
        QTcpServer server;QVERIFY(server.listen(QHostAddress::LocalHost,0));Tcp tcp("UI_TCP");manager.addDevice("UI_TCP",&tcp);QVERIFY(manager.configureUiProtocol(kind ? "custom" : "standard", {{5, "UI_TCP"}}));
        tcp.portConnect({"127.0.0.1",server.serverPort()});QTRY_VERIFY(tcp.isConnected());QTRY_VERIFY(server.hasPendingConnections());QScopedPointer<QTcpSocket> connection(server.nextPendingConnection());
        const int before=snapshots.size();connection->write(report.left(5));connection->flush();QTest::qWait(10);QCOMPARE(snapshots.size(),before);connection->write(report.mid(5));connection->flush();QTRY_COMPARE(snapshots.size(),before+1);
        QTRY_VERIFY(connection->bytesAvailable()>0);QCOMPARE(connection->readAll(),peer(shell,0x85,hex("00010520"),true));tcp.disconnect();
    }
};
QTEST_GUILESS_MAIN(UiBusinessTest)
#include "tst_ui_business.moc"
