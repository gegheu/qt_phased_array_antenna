#include <QtTest>
#include <QtEndian>
#include <QBuffer>
#include "TerminalModemProtocol.h"
#include "CommManager.h"
#include "SerialPort.h"
#include "Tcp.h"
#include "Udp.h"
#include <QNetworkDatagram>

using Protocol = TerminalModemProtocol;
namespace {
QByteArray hex(const char* value) { return QByteArray::fromHex(value); }
template<class T> void appendNumber(QByteArray& data, T value) {
    uchar bytes[sizeof(T)]; qToBigEndian(value, bytes);
    data.append(reinterpret_cast<const char*>(bytes), sizeof(T));
}
// Independent incoming fixture generator, plus fixed wire vectors below.
QByteArray incoming(quint8 command, const QByteArray& body, int lengthDifference = 0) {
    QByteArray inner;
    appendNumber<quint16>(inner, quint16(1 + body.size() - lengthDifference));
    inner.append(char(command)); inner.append(body);
    quint8 sum = command;
    for (char b : body) sum = quint8(sum + quint8(b));
    inner.append(char(sum));
    QByteArray wire(1, char(0x7E));
    for (char b : inner) {
        if (quint8(b) == 0x7D || quint8(b) == 0x7E) { wire.append(char(0x7D)); wire.append(char(quint8(b) ^ 0x20)); }
        else wire.append(b);
    }
    wire.append(char(0x7E)); return wire;
}
QByteArray tlv(quint8 key, const QByteArray& value) {
    QByteArray body; body.append(char(key)); body.append(char(value.size())); body.append(value); return body;
}
Protocol::Frame lastFrame(const QSignalSpy& spy) { return qvariant_cast<Protocol::Frame>(spy.last().at(0)); }
class MemoryPort : public ICommunication {
public:
    explicit MemoryPort(const QString& id) : ICommunication(id) { buffer.open(QIODevice::ReadWrite); }
    bool connected = false;
    QByteArray written;
    QBuffer buffer;
    void portConnect(const QVariantList&) override { connected = true; emit connectStatus(instanceId(), true, {}); }
    bool isConnected() const override { return connected; }
    void receive(const QByteArray& data) {
        buffer.close(); buffer.setData(data); buffer.open(QIODevice::ReadWrite); readData();
    }
protected:
    qint64 writeData(const QByteArray& data) override { written.append(data); return data.size(); }
    QIODevice* getDevice() override { return &buffer; }
    void doDisconnect() override { connected = false; emit connectStatus(instanceId(), false, {}); }
};
class TestProtocol : public IProtocol {
public:
    int received = 0;
    QByteArray buildCommand(const QByteArray& body, const QVariantMap&) override { return body; }
    void parseResponse(const QByteArray&) override { ++received; }
};
}
class TerminalModemTests : public QObject {
    Q_OBJECT
private slots:
    void navigationFieldLayout() {
        NavigaProtocol protocol;
        NavigaProtocol::NavigaStatusFrame status;
        int count = 0;
        connect(&protocol, &NavigaProtocol::navigaStatusReceived, this,
            [&](const auto& frame) { ++count; status = frame; });
        QByteArray frame(80, 0);
        frame.replace(0, 11, hex("aa554c0a000000fe01000c"));
        frame.replace(11, 4, hex("0000c03f")); // 1.5
        frame.replace(51, 8, hex("80969800806967ff")); // +1 and -1 degrees
        frame.replace(71, 8, hex("01000000e803feff")); // 65536 + 1000 ms, -2 mm
        protocol.parseResponse(frame.left(79));
        QCOMPARE(count, 0);
        protocol.parseFrame(frame);
        QCOMPARE(count, 1);
        QCOMPARE(status.timeCount, quint32(10));
        QCOMPARE(status.xAngularVelocity, 1.5f);
        QCOMPARE(status.longitude, 1.0);
        QCOMPARE(status.latitude, -1.0);
        QCOMPARE(status.heaveDisplacement, qint16(-2));
        QCOMPARE(status.utcMs, quint64(66536));
        QCOMPARE(status.beijingTime, QString("1970-01-01 08:01:06.536"));
        QVERIFY(status.hasWorkStation && status.positionOk && !status.headingOk);
        QCOMPARE(status.positionType, quint8(0xfe));
        QCOMPARE(status.satelliteCount, quint8(12));
        frame[3] = 0;
        protocol.parseResponse(frame);
        QVERIFY(status.hasWorkModeSelfTest && !status.hasWorkStation);
        QCOMPARE(status.workMode, quint8(0xfe));
        QCOMPARE(status.selfTest, quint32(0x0c0001));
        frame.replace(7, 4, hex("0000c0bf"));
        frame[3] = 20;
        protocol.parseResponse(frame);
        QVERIFY(status.hasDeviceTemp);
        QCOMPARE(status.deviceTemp, -1.5f);
        frame[3] = 30;
        protocol.parseResponse(frame);
        QVERIFY(status.hasHdop && !status.hasDeviceTemp);
        QCOMPARE(status.hdop, -1.5f);
    }

    void incompleteLegacyFrames() {
        AntennaProtocol antenna;
        PowerProtocol power;
        VFProtocol vf;
        int received = 0;
        connect(&antenna, &AntennaProtocol::AnteEvent, this, [&] { ++received; });
        connect(&power, &PowerProtocol::powerStatusReceived, this, [&] { ++received; });
        const auto reply = hex("aa55040006123450146f");
        for (int n = 0; n < reply.size(); ++n) antenna.parseResponse(reply.left(n));
        antenna.parseResponse(hex("aa5504ffff0000146f"));
        antenna.parseResponse(hex("aa5504000300146f"));
        QByteArray record(37, 0);
        record.replace(0, 5, hex("1acf55aabd"));
        record.replace(35, 2, hex("fc1d"));
        power.parseResponse(record.left(36));
        QCOMPARE(received, 0);
        QVERIFY(vf.buildCommand("ab").isEmpty());
        antenna.parseResponse(reply);
        power.parseResponse(record);
        QCOMPARE(received, 2);
    }

    void deviceRoutingAndReplacement() {
        auto& manager = CommunicationManager::instance();
        MemoryPort old("same"), current("same"), other("same");
        manager.addDevice("replace", &old);
        TestProtocol test;
        QVERIFY(manager.selectProtocol("replace", CommunicationManager::ProtocolMode::Test, &test));
        old.receive("first");
        QCOMPARE(test.received, 1);
        manager.addDevice("replace", &current, CommunicationManager::Reception::ExplicitOnly);
        manager.addDevice("other", &other);
        int legacy = 0;
        connect(manager.getVFProtocol(), &VFProtocol::varFreqResponse, &current, [&] { ++legacy; });
        current.receive(hex("5a01a5"));
        QCOMPARE(legacy, 0);
        other.receive(hex("5a01a5"));
        QCOMPARE(legacy, 1);
        QVERIFY(manager.selectProtocol("replace", CommunicationManager::ProtocolMode::Test, &test));
        old.receive("stale");
        current.dataReceived("wrong", "discard");
        current.receive("new");
        QCOMPARE(test.received, 2);
    }

    void goldenCommands() {
        Protocol p;
        QCOMPARE(p.buildQueryCommand(), hex("7e000182827e"));
        QCOMPARE(p.buildQueryCommand(true), hex("7e000186867e"));
        QCOMPARE(p.buildSetCommand(Protocol::SetBeamOne, {{0x02, hex("00004c2c")}}), hex("7e000780020400004c2cfe7e"));
        QCOMPARE(p.buildSetCommand(Protocol::SetFourMultiplexOne, {{0x02, hex("00004c2c")}}), hex("7e0007c0020400004c2c3e7e"));
        QCOMPARE(p.buildProactiveResponse({{0x81,0x20}}), hex("7e0003858120267e"));
        QCOMPARE(p.buildSetCommand(Protocol::SetBeamTwo, {{0x04, hex("00007e7d")}}), hex("7e000790040400007d5e7d5d937e"));
        QVERIFY(p.buildCommand({}, {}).isEmpty());
        QVERIFY(p.buildCommand("x", {{"order_word",Protocol::Query}}).isEmpty());
        QVERIFY(p.buildSetCommand(0x88, {{0x02,hex("00000000")}}).isEmpty());
        QVERIFY(p.buildSetCommand(0x80, {{0x02,hex("0000")}}).isEmpty());
        QVERIFY(p.buildSetCommand(0x80, {{0x05,hex("00000000")}}).isEmpty());
    }
    void registeredDispatch() {
        Protocol p; QSignalSpy frames(&p, &Protocol::frameReceived), replies(&p, &Protocol::responseReady);
        p.parseResponse(hex("7e00058102200421c87e"));
        QCOMPARE(frames.size(), 1); QCOMPARE(lastFrame(frames).results.value(0x02), quint8(0x20));
        QCOMPARE(p.results().value(0x04), quint8(0x21));
        p.parseResponse(hex("7e000783020400004c2c017e"));
        QCOMPARE(frames.size(), 2); QCOMPARE(p.values().value("send_frequency_mhz").toUInt(), 19500u);
        p.parseResponse(hex("7e000484810100067e"));
        QCOMPARE(frames.size(), 3); QCOMPARE(replies.size(), 1);
        QCOMPARE(replies.at(0).at(0).toByteArray(), hex("7e0003858120267e"));
        p.parseResponse(hex("7e0004876e0141377e"));
        QCOMPARE(frames.size(), 4); QCOMPARE(p.values().value("device_name").toByteArray(), QByteArray("A"));
        p.parseResponse(incoming(0x88, {})); QCOMPARE(frames.size(), 4);
    }
    void chunking_data() {
        QTest::addColumn<int>("split");
        for (int i = 0; i <= 14; ++i) QTest::newRow(qPrintable(QString::number(i))) << i;
    }
    void chunking() {
        QFETCH(int, split);
        Protocol p; QSignalSpy frames(&p, &Protocol::frameReceived);
        const auto wire = incoming(0x83, tlv(0x04, hex("00007e7d")));
        p.parseResponse("noise"); p.parseResponse(wire.left(split)); p.parseResponse(wire.mid(split));
        QCOMPARE(frames.size(), 1); QCOMPARE(p.values().value("recv_frequency_mhz_0").toUInt(), 32381u);
        p.parseResponse(wire + wire + wire.mid(1)); // shared end/start flag
        QCOMPARE(frames.size(), 4);
    }
    void unknownAndFourBeams() {
        Protocol p; QSignalSpy frames(&p, &Protocol::frameReceived), unknown(&p, &Protocol::unknownParameter);
        const auto body = tlv(0xEE, hex("7e7d")) + tlv(0x64, hex("00007274")) + tlv(0x6D, hex("23281194")) + tlv(0x84, hex("00"));
        p.parseResponse(incoming(0x83, body));
        QCOMPARE(frames.size(), 1); QCOMPARE(unknown.size(), 2);
        QCOMPARE(p.values().value("recv_frequency_mhz_3").toUInt(), 29300u);
        QCOMPARE(p.values().value("azimuth_deg_3").toDouble(), 90.0);
        QCOMPARE(p.values().value("elevation_deg_3").toDouble(), 45.0);
        QVERIFY(!p.values().contains("recv_frequency_mhz_4"));
        QCOMPARE(lastFrame(frames).parameters.first().value, hex("7e7d"));
    }
    void fieldWidthsAndUnits() {
        Protocol p;
        p.parseResponse(incoming(0x83, tlv(0x01, hex("0001010102030102030401f4")) +
            tlv(0x06, hex("07d0")) + tlv(0x07, hex("0064")) + tlv(0x14, hex("ea84")) +
            tlv(0x46, hex("292232ec1e"))));
        const auto star = p.values().value("star_cutting").toMap();
        QCOMPARE(star.value("gps_week").toUInt(), 0x010203u);
        QCOMPARE(star.value("gps_sec").toUInt(), 0x01020304u);
        QCOMPARE(star.value("gps_msec").toUInt(), 500u);
        QCOMPARE(p.values().value("buc_attenuation_db").toDouble(), 20.0);
        QCOMPARE(p.values().value("bdc_attenuation_db_0").toDouble(), 1.0);
        QCOMPARE(p.values().value("temperature_raw").toUInt(), 60036u);
        QCOMPARE(p.values().value("antenna_ability").toMap().value("minimum_gt_db_k").toDouble(), -2.0);
        p.parseResponse(incoming(0x83, tlv(0x47, hex("46")) + tlv(0x47, hex("07d0"))));
        QCOMPARE(p.values().value("send_channel_gain_db").toUInt(), 70u);
        QCOMPARE(p.values().value("bdc_attenuation_db_2").toDouble(), 20.0);
    }
    void escapedLengthAndChecksum() {
        Protocol p; QSignalSpy frames(&p, &Protocol::frameReceived);
        auto wire = incoming(0x83, tlv(0xEE, QByteArray(123,'A')));
        QVERIFY(wire.startsWith(hex("7e007d5e83")));
        for (char b : wire) p.parseResponse(QByteArray(1,b));
        QCOMPARE(frames.size(),1);
        wire = incoming(0x83, tlv(0xEE,hex("0b")));
        QVERIFY(wire.endsWith(hex("7d5d7e")));
        p.parseResponse(wire); QCOMPARE(frames.size(),2);
        p.parseResponse(incoming(0x83,tlv(0xEE,QByteArray(248,'A')))); QCOMPARE(frames.size(),3);
        p.parseResponse(incoming(0x83,tlv(0xEE,QByteArray(249,'A')))); QCOMPARE(frames.size(),3);
    }
    void todAndAcknowledgement() {
        Protocol p; QSignalSpy replies(&p, &Protocol::responseReady);
        QByteArray tod;
        appendNumber<quint16>(tod, 2026); tod.append(char(11)); tod.append(char(2));
        appendNumber<qint32>(tod, 12345);
        appendNumber<qint32>(tod, -123456789); appendNumber<qint32>(tod, 456789012);
        appendNumber<qint32>(tod, -1234);
        appendNumber<qint32>(tod, -100); appendNumber<qint32>(tod, 200); appendNumber<qint32>(tod, 0);
        appendNumber<quint16>(tod, 27000); appendNumber<qint16>(tod, -250); appendNumber<qint16>(tod, 150);
        appendNumber<qint32>(tod, -100000); appendNumber<qint32>(tod, 200000); appendNumber<qint32>(tod, 0);
        QCOMPARE(tod.size(), 50);
        p.parseResponse(incoming(0x84, tlv(0x81, hex("00")) + tlv(0x82, tod)));
        auto values = p.values().value("tod").toMap();
        QCOMPARE(values.value("longitude_deg").toDouble(), -12.3456789);
        QCOMPARE(values.value("latitude_deg").toDouble(), 45.6789012);
        QCOMPARE(values.value("altitude_m").toDouble(), -1.234);
        QCOMPARE(values.value("pitch_deg").toDouble(), -2.5);
        QCOMPARE(values.value("x_gyro_dps").toDouble(), -1.0);
        QVERIFY(!values.contains("utc_unix_ms"));
        QCOMPARE(replies.size(), 1);
        QCOMPARE(replies.at(0).at(0).toByteArray(), hex("7e00058581208220c87e"));
    }
    void invalidFramesAreAtomic() {
        Protocol p; QSignalSpy frames(&p, &Protocol::frameReceived), replies(&p, &Protocol::responseReady);
        const auto initial = incoming(0x83, tlv(0x02, hex("00004c2c")));
        p.parseResponse(initial); QCOMPARE(frames.size(), 1);
        auto badChecksum = initial; badChecksum[badChecksum.size()-2] = char(0);
        const QVector<QByteArray> bad{
            badChecksum, incoming(0x83, tlv(0x02, hex("00000001")), 2),
            incoming(0x83, hex("0204000000010403000000")),
            incoming(0x83, hex("020400000001ee05aabb")),
            incoming(0x83, hex("ee")), incoming(0x81, hex("02")),
            incoming(0x84, hex("810100820100")),
            hex("7e00017d007e"), hex("7e00017d7e"), hex("7e017e")
        };
        for (const auto& wire : bad) p.parseResponse(wire);
        QCOMPARE(frames.size(), 1); QCOMPARE(replies.size(), 0);
        QCOMPARE(p.values().value("send_frequency_mhz").toUInt(), 19500u);
        p.parseResponse(QByteArray(1,char(0x7E)) + QByteArray(600,'x') + initial);
        QCOMPARE(frames.size(), 2); // resynchronized after bounded discard
    }
    void lengthCompatibility() {
        Protocol p; QSignalSpy frames(&p, &Protocol::frameReceived);
        const auto legacy = incoming(0x83, tlv(0x02, hex("00004c2c")), 1);
        p.setLengthPolicy(Protocol::LengthPolicy::Strict); p.parseResponse(legacy); QCOMPARE(frames.size(), 0);
        p.setLengthPolicy(Protocol::LengthPolicy::SourceCompatible); p.parseResponse(legacy);
        QCOMPARE(frames.size(), 1); QVERIFY(lastFrame(frames).source_length_compatibility);
        p.parseResponse(incoming(0x84, tlv(0x81, hex("00")), 1)); QCOMPARE(frames.size(), 2);
        QByteArray factory;
        for (quint8 key = 0x6E; key <= 0x72; ++key) factory += tlv(key, QByteArray(3,'A'));
        p.parseResponse(incoming(0x87, factory, 10)); QCOMPARE(frames.size(), 3);
        p.parseResponse(incoming(0x87, tlv(0x6E,QByteArray(20,'A')), 10)); QCOMPARE(frames.size(), 3);
    }
    void independentObjectsAndReset() {
        Protocol a,b; QSignalSpy aFrames(&a,&Protocol::frameReceived), bFrames(&b,&Protocol::frameReceived);
        auto wire = incoming(0x83, tlv(0x02, hex("00004c2c")));
        a.parseResponse(wire.left(5)); b.parseResponse(wire.mid(5));
        QCOMPARE(aFrames.size(),0); QCOMPARE(bFrames.size(),0);
        a.parseResponse(wire.mid(5)); QCOMPARE(aFrames.size(),1); QVERIFY(b.values().isEmpty());
        a.reset(); QVERIFY(a.values().isEmpty()); a.parseResponse(wire.mid(5)); QCOMPARE(aFrames.size(),1);
    }
    void serialAndTcpInputs() {
        auto& manager = CommunicationManager::instance();
        SerialPort serial("standard_serial_source"); Tcp tcp("standard_tcp_source");
        manager.addDevice("standard_serial", &serial); manager.addDevice("standard_tcp", &tcp);
        QVERIFY(manager.selectProtocol("standard_serial",CommunicationManager::ProtocolMode::Standard));
        QVERIFY(manager.selectProtocol("standard_tcp",CommunicationManager::ProtocolMode::Standard));
        QSignalSpy frames(&manager, &CommunicationManager::standardFrameReceived);
        const auto wire = incoming(0x83, tlv(0x02, hex("00004c2c")));
        serial.dataReceived(serial.instanceId(),wire.left(5)); tcp.dataReceived(tcp.instanceId(),wire);
        QCOMPARE(frames.size(),1); QCOMPARE(frames.at(0).at(0).toString(),QString("standard_tcp"));
        serial.dataReceived(serial.instanceId(),wire.mid(5)); QCOMPARE(frames.size(),2);
        QVERIFY(manager.getStandardProtocol("standard_serial") != manager.getStandardProtocol("standard_tcp"));
    }
    void selectedModeAndSendPath() {
        auto& manager = CommunicationManager::instance(); MemoryPort port("memory_source");
        TestProtocol test;
        manager.addDevice("memory", &port);
        QVERIFY(!manager.selectProtocol("memory",CommunicationManager::ProtocolMode::Test));
        QVERIFY(manager.selectProtocol("memory",CommunicationManager::ProtocolMode::Standard));
        QString error;
        QCOMPARE(manager.sendStandardCommand("memory",{},{{"order_word",0x82}},&error),qint64(-1));
        port.portConnect({});
        QVERIFY(!manager.selectProtocol("memory",CommunicationManager::ProtocolMode::Test,&test));
        QCOMPARE(manager.sendStandardCommand("memory",{},{{"order_word",0x82}},&error),qint64(6));
        QCOMPARE(port.written,hex("7e000182827e")); QVERIFY(error.isEmpty());
        QCOMPARE(manager.sendFrame("memory",hex("eb900000"),&error),qint64(-1));
        port.written.clear(); port.receive(hex("7e000484810100067e"));
        QCOMPARE(port.written,hex("7e0003858120267e"));
        port.receive(incoming(0x83,tlv(0x02,hex("00004c2c"))));
        QVERIFY(!manager.getStandardProtocol("memory")->values().isEmpty());
        port.disconnect(); QVERIFY(manager.getStandardProtocol("memory")->values().isEmpty());
        QVERIFY(manager.selectProtocol("memory",CommunicationManager::ProtocolMode::Test,&test));
        port.receive(hex("7e000484810100067e")); QCOMPARE(test.received,1);
        QVERIFY(!manager.getStandardProtocol("memory"));
        QCOMPARE(manager.sendStandardCommand("memory",{},{{"order_word",0x82}},&error),qint64(-1));
        QVERIFY(manager.selectProtocol("memory",CommunicationManager::ProtocolMode::Disabled));
        port.receive(hex("7e000484810100067e")); QCOMPARE(test.received,1);
    }
    void udpDatagramBoundariesAndBaseInterface() {
        Udp receiver("udp_receive");
        QSignalSpy data(&receiver, &ICommunication::dataReceived);
        receiver.portConnect({"127.0.0.1", 0, "", 0});
        QVERIFY(receiver.isConnected()); QVERIFY(receiver.localPort());
        QCOMPARE(receiver.write("no-peer"), qint64(-1));
        QUdpSocket sender;
        QVERIFY(sender.bind(QHostAddress(QHostAddress::LocalHost), quint16(0)));
        for (const auto& payload : {QByteArray("first"), QByteArray("second"), QByteArray()})
            QCOMPARE(sender.writeDatagram(payload, QHostAddress::LocalHost, receiver.localPort()), qint64(payload.size()));
        ICommunication* base = &receiver;
        base->readData(); // virtual dispatch must preserve datagrams too
        QTRY_COMPARE(data.size(), 3);
        QCOMPARE(data.at(0).at(1).toByteArray(), QByteArray("first"));
        QCOMPARE(data.at(1).at(1).toByteArray(), QByteArray("second"));
        QCOMPARE(data.at(2).at(1).toByteArray(), QByteArray());
        receiver.disconnect(); QVERIFY(!receiver.isConnected());
    }
    void udpPeerFilterAndSend() {
        QUdpSocket peer, foreign;
        QVERIFY(peer.bind(QHostAddress(QHostAddress::LocalHost), quint16(0)));
        QVERIFY(foreign.bind(QHostAddress(QHostAddress::LocalHost), quint16(0)));
        Udp receiver("udp_peer"); QSignalSpy data(&receiver,&ICommunication::dataReceived);
        receiver.portConnect({"127.0.0.1",0,"127.0.0.1",peer.localPort()});
        QVERIFY(receiver.isConnected());
        foreign.writeDatagram("foreign",QHostAddress::LocalHost,receiver.localPort());
        peer.writeDatagram("trusted",QHostAddress::LocalHost,receiver.localPort());
        QTRY_COMPARE(data.size(),1); QCOMPARE(data.at(0).at(1).toByteArray(),QByteArray("trusted"));
        QCOMPARE(receiver.write("reply"),qint64(5));
        QTRY_VERIFY(peer.hasPendingDatagrams()); QCOMPARE(peer.receiveDatagram().data(),QByteArray("reply"));
    }
    void udpInvalidConfigurationAndOccupiedPort() {
        Udp first("udp_first"), second("udp_second");
        QSignalSpy status(&second,&ICommunication::connectStatus);
        first.portConnect({"127.0.0.1",0,"",0}); QVERIFY(first.isConnected());
        second.portConnect({"127.0.0.1",first.localPort(),"",0});
        QVERIFY(!second.isConnected()); QVERIFY(!status.last().at(2).toString().isEmpty());
        for (const QVariantList& params : {QVariantList{}, QVariantList{"bad",0,"",0},
            QVariantList{"127.0.0.1",65536,"",0}, QVariantList{"127.0.0.1",0,"127.0.0.1",0}}) {
            second.portConnect(params); QVERIFY(!second.isConnected());
        }
        second.portConnect({"127.0.0.1",0,"",0}); QVERIFY(second.isConnected());
        second.disconnect(); first.disconnect();
    }
    void udpManagerDoesNotJoinPackets() {
        QUdpSocket peer; QVERIFY(peer.bind(QHostAddress(QHostAddress::LocalHost),quint16(0)));
        Udp port("udp_manager_source"); auto& manager=CommunicationManager::instance();
        manager.addDevice("udp_manager",&port);
        QVERIFY(manager.selectProtocol("udp_manager",CommunicationManager::ProtocolMode::Standard));
        port.portConnect({"127.0.0.1",0,"127.0.0.1",peer.localPort()}); QVERIFY(port.isConnected());
        QSignalSpy frames(&manager,&CommunicationManager::standardFrameReceived);
        const auto wire=hex("7e000783020400004c2c017e");
        peer.writeDatagram(wire.left(5),QHostAddress::LocalHost,port.localPort());
        peer.writeDatagram(wire.mid(5),QHostAddress::LocalHost,port.localPort());
        peer.writeDatagram(wire,QHostAddress::LocalHost,port.localPort());
        QTRY_COMPARE(frames.size(),1);
        QCOMPARE(frames.at(0).at(0).toString(),QString("udp_manager"));
        peer.writeDatagram(hex("7e000484810100067e"),QHostAddress::LocalHost,port.localPort());
        QTRY_COMPARE(frames.size(),2); QTRY_VERIFY(peer.hasPendingDatagrams());
        QCOMPARE(peer.receiveDatagram().data(),hex("7e0003858120267e"));
        QCOMPARE(manager.getStandardProtocol("udp_manager")->values().value("send_frequency_mhz").toUInt(),19500u);
        QString error;
        QCOMPARE(manager.sendStandardCommand("udp_manager",{},{{"order_word",0x82}},&error),qint64(6));
        QTRY_VERIFY(peer.hasPendingDatagrams()); QCOMPARE(peer.receiveDatagram().data(),hex("7e000182827e"));
    }
};
QTEST_GUILESS_MAIN(TerminalModemTests)
#include "tst_terminal_modem.moc"
