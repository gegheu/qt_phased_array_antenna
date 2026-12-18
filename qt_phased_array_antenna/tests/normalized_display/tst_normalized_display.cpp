#include <QtTest>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTextEdit>
#include <QComboBox>
#include "ProtocolFactory.h"
#include "template/LineProtocol.h"
#include <QPointer>
#include <limits>
#include <cstring>
#include "mainwindow.h"
#include "CommManager.h"
#include "CommunicationBar.h"
#include "SerialPort.h"
#include "Tcp.h"
#include "Udp.h"
#include "TcpConfigDialog.h"
#include "SerialConfigDialog.h"
#include "SerialPortManager.h"
#include "AnteCtrl.h"
#include "powerCtrl.h"
#include "variableFreq.h"
#include "StatusDisplay.h"
#include <QTabWidget>
#include <QTabBar>
#include "LEOTrackPage.h"
#include "DirectionIndicator.h"
#include <QScrollArea>
#include <QScrollBar>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QNetworkDatagram>
#include <QMessageBox>

using namespace DeviceData;
namespace {
class CapturePort : public ICommunication {
public:
    explicit CapturePort(const QString& id) : ICommunication(id) {}
    QByteArray bytes;
    QVariantList settings;
    bool opened = false;
    bool isConnected() const override { return opened; }
    void portConnect(const QVariantList& params) override {
        settings = params;
        opened = true;
        emit connectStatus(instanceId(), true, {});
    }
protected:
    QIODevice* getDevice() override { return nullptr; }
    qint64 writeData(const QByteArray& data) override { bytes += data; return data.size(); }
    void doDisconnect() override {
        opened = false;
        emit connectStatus(instanceId(), false, {});
    }
};

class MessageCloser : public QObject {
public:
    int count = 0;
    QString message;
    MessageCloser() { qApp->installEventFilter(this); }
    ~MessageCloser() override { qApp->removeEventFilter(this); }
    bool eventFilter(QObject* object, QEvent* event) override {
        if (event->type() == QEvent::Show)
            if (auto* box=qobject_cast<QMessageBox*>(object)) {
                QTimer::singleShot(50,box,[this,box] {
                    ++count; message=box->text(); box->accept();
                });
            }
        return false;
    }
};
QWidget* page(MainWindow& window, const char* name) {
    auto* result = window.findChild<QWidget*>(QLatin1String(name));
    Q_ASSERT(result); return result;
}
QString value(QWidget* root, const char* name) {
    auto* edit = root->findChild<QLineEdit*>(QLatin1String(name));
    Q_ASSERT(edit); return edit->text();
}
int boundEdits(QWidget* root) {
    int count = 0;
    for (auto* edit : root->findChildren<QLineEdit*>()) {
        if (!edit->property("dataAvailable").isValid()) continue;
        Q_ASSERT(edit->isReadOnly());
        if (edit->property("dataAvailable").toBool()) ++count;
    }
    return count;
}
int boundLeds(QWidget* root) {
    int count = 0;
    for (auto* label : root->findChildren<QLabel*>())
        if (label->property("statusCode").isValid()) ++count;
    return count;
}
DisplaySnapshot sample() {
    DisplaySnapshot s;
    auto& p = s.power.emplace();
    for (std::size_t i = 0; i < PowerChannels; ++i) {
        p.channels[i].voltage_v = float(12.0 + i);
        p.channels[i].current_a = float(0.25 + i);
    }
    p.channels[0].voltage_v = 0.0f; // A real zero must remain distinct from missing.
    p.input_power_w = 123.0f; p.temperature_c = -5.5f;
    auto& n = s.navigation.emplace();
    n.position_complete = 1; n.heading_complete = 0; n.position_type = 0xAB;
    n.satellite_count = 300;
    for (int i = 0; i < 3; ++i) {
        n.angular_velocity_dps[i] = float(i + 0.125);
        n.acceleration_mps2[i] = float(i - 1.5);
        n.velocity_nue_mps[i] = float(i + 10.25);
    }
    n.altitude_m = -15.25f; n.longitude_deg = 116.1234567; n.latitude_deg = -39.7654321;
    n.roll_deg = -12.3456f; n.heading_deg = 123.5f; n.pitch_deg = -1.25f;
    n.navigation_time_ms = std::uint64_t(9007199254740993ULL);
    n.utc_unix_ms = std::int64_t(0); n.week_time_ms = 123456789u; n.heave_mm = -1234;
    n.work_mode = 0xAB; n.self_test_flags = 0x123456u;
    n.temperature_c = 25.125f; n.position_accuracy_m = 0.125f;
    s.antenna.emplace().operation_kind = 0xFE;
    auto& w = s.wave.emplace();
    w.beam_setting_result = 1; w.subarray_setting_result = 2; w.wave_control_health = 0xA1;
    for (std::size_t i = 0; i < Beams; ++i) {
        w.beams[i].azimuth_deg = float(i + 0.125); w.beams[i].elevation_deg = -float(i + 0.5);
        w.beams[i].beam_type = std::uint8_t(i + 20); w.beams[i].frequency = 28.25 + i;
        w.beams[i].state = std::uint8_t(i + 30);
        for (std::size_t sub = 0; sub < RxSubarrays; ++sub) w.rx_state[sub][i] = std::uint8_t(40 + sub + i);
        for (std::size_t sub = 0; sub < TxSubarrays; ++sub) w.tx_state[sub][i] = std::uint8_t(70 + sub + i);
    }
    w.max_subarray_power = 2.5f; w.max_power_subarray_id = 12;
    w.max_temperature = -1.25f; w.max_temperature_subarray = 2; w.array_number = 65530;
    w.wave_control_status_code = 0xABCDEF12u; w.fault_type = 0xA123; w.fault_subarray_id = 8;
    auto& h = s.high_orbit.emplace();
    for (std::size_t i = 0; i < Beams; ++i) {
        h.if_channels[i].up_frequency_hz = std::uint64_t(28123456789ULL + i);
        h.if_channels[i].down_frequency_hz = std::uint64_t(19123456789ULL + i);
        h.if_channels[i].state = std::uint8_t(i + 1);
        auto& rx = h.rx_beams[i]; auto& tx = h.tx_beams[i];
        rx.power_state = 0xA1; rx.converter_state = 0xA2; rx.receiver_state = 0xA3;
        rx.work_state = 0xA4; rx.work_mode = 0xA5;
        rx.azimuth_deg = float(i + 1.25); rx.off_axis_deg = float(i - 2.5);
        tx.power_state = 0xB1; tx.converter_state = 0xB2; tx.work_state = 0xB3; tx.work_mode = 0xB4;
        tx.azimuth_deg = -float(i + 3.75); tx.off_axis_deg = float(i + 4.5);
    }
    h.terminal.roll_deg = -1.0f; h.terminal.heading_deg = 2.0f; h.terminal.pitch_deg = 3.0f;
    h.terminal.altitude_m = 123.25f; h.terminal.longitude_deg = 120.1234567; h.terminal.latitude_deg = 30.7654321;
    auto& calc = s.high_orbit_calculated.emplace();
    calc.theoretical_azimuth_deg = 1.125f; calc.theoretical_elevation_deg = 2.25f;
    calc.converted_azimuth_deg = 3.375f; calc.converted_off_axis_deg = 4.5f;
    auto& r = s.signal_receiver.emplace();
    r.work_mode = 1; r.voltage_mapping_enabled = 0; r.report_period = 500u;
    r.beacon.frequency = 123.5; r.beacon.capture_range = 25.25; r.beacon.refresh_period = 20u;
    r.detect.carrier_frequency = 234.5; r.detect.symbol_rate = 1234567.5;
    r.detect.search_range = 12.25; r.detect.rolloff = 0.35f; r.detect.refresh_period = 30u;
    auto& home = s.home.emplace();
    for (int i = 0; i < 6; ++i) home.device_state[i] = std::uint8_t(i % 3);
    home.navigation = n; home.up_frequency_hz = std::uint64_t(30123456789ULL);
    home.down_frequency_hz = std::uint64_t(18123456789ULL);
    auto& leo = s.leo.emplace();
    leo.countdown_ms = -1234; leo.current_utc_unix_ms = std::int64_t(0);
    leo.start_utc_unix_ms = std::int64_t(1000); leo.end_utc_unix_ms = std::int64_t(11000); leo.duration_s = 10;
    Text64 name{}; const QByteArray utf8 = QStringLiteral("卫星A").toUtf8();
    std::memcpy(name.data(), utf8.constData(), std::size_t(utf8.size())); leo.satellite_name_utf8 = name;
    leo.elevation_range_deg = {1.25f, 2.5f}; leo.azimuth_range_deg = {-3.75f, 4.0f};
    for (int i = 0; i < 3; ++i) { leo.stage_pointing[i].elevation_deg = float(i + 1); leo.stage_pointing[i].azimuth_deg = -float(i + 1); }
    return s;
}
}

class NormalizedDisplayTest : public QObject {
    Q_OBJECT
private slots:
    void serialDialogAndBinding();
    void legacyButtonFrames();
    void unchangedSnapshotPreservesSelection();
    void initialMissingAndIdle();
    void leoEphemerisClock();
    void leoFileReplay();
    void leoRemoteSamples();
    void leoSerialReports();
    void tabCaptionsFit();
    void allPagesAndArrayEndpoints();
    void missingValuesAndUnknownEnums();
    void settingsDoNotBecomeReadback();
    void legacySignalsCannotOverwrite();
    void receiverLifecycle();
    void destroyWithQueuedInput();
    void configuredStandardSources();
    void networkConfigurationFields();
    void networkPanelLoopback();
    void onlyActualErrorsPrompt();
    void businessProtocolButtons_data();
    void businessProtocolButtons();
    void businessRemoteSources();
    void homeSummary();
    void protocolRegistryAndSettings();
    void independentSerialPages();
    void mixedInterfaces();
    void protocolCompatibility();
    void businessReplyMessages();
};

void NormalizedDisplayTest::serialDialogAndBinding() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    struct Restore {
        QString previous = QDir::currentPath();
        ~Restore() { QDir::setCurrent(previous); }
    } restore;
    QVERIFY(QDir::setCurrent(temp.path()));

    QWidget page;
    QPushButton configure(&page), toggle(&page);
    SerialControls serial(&page, &configure, &toggle);
    CapturePort first("first"), second("second");
    serial.setDevice(&first);
    serial.setDevice(&second);
    first.portConnect({});
    QVERIFY(configure.isEnabled());
    auto& manager = SerialPortManager::instance();
    auto* scan = manager.findChild<QTimer*>();
    QVERIFY(scan && !scan->isActive());
    QTimer::singleShot(0, &page, [&] {
        auto* dialog = page.findChild<SerialConfigDialog*>();
        if (!dialog) return;
        const bool scanning = scan->isActive();
        manager.portsChanged({"COM10 mock", "COM1 mock"});
        dialog->setCurrentConfig("COM1", 123456, QSerialPort::Data7, QSerialPort::OddParity,
                                 QSerialPort::TwoStop, false);
        const auto port = dialog->portName();
        const bool hex = dialog->hexDisplay();
        dialog->findChild<QPushButton*>("okButton")->click();
        QVERIFY(scanning);
        QCOMPARE(port, QString("COM1"));
        QVERIFY(!hex);
    });
    configure.click();
    QVERIFY(!scan->isActive());
    toggle.setText("Open");
    toggle.click();
    QVERIFY(second.isConnected());
    QCOMPARE(second.settings, QVariantList({"COM1", 123456, int(QSerialPort::Data7),
                                          int(QSerialPort::OddParity), int(QSerialPort::TwoStop)}));
    QVERIFY(!configure.isEnabled());
    toggle.setText("Close");
    toggle.click();
    QVERIFY(!second.isConnected());
    QVERIFY(configure.isEnabled());
    QSettings settings("config.ini", QSettings::IniFormat);
    QVERIFY(settings.value("BaudRates/myBaud").toStringList().contains("123456"));
    QCOMPARE(settings.value("Serial_second/Port").toString(), QString("COM1"));
    settings.setValue("Serial_first/Port", "COM8");
    settings.setValue("Serial_first/Baud", 9600);
    settings.sync();
    first.disconnect();
    serial.setDevice(&first);
    QVERIFY(!first.isConnected());
    toggle.click();
    QCOMPARE(first.settings.first().toString(), QString("COM8"));
    QCOMPARE(first.settings.at(1).toInt(), 9600);
    QPushButton config2(&page), toggle2(&page);
    SerialControls another(&page, &config2, &toggle2);
    another.setDevice(&second);
    toggle2.click();
    QVERIFY(first.isConnected() && second.isConnected());
    QCOMPARE(second.settings.first().toString(), QString("COM1"));
    QCOMPARE(second.settings.at(1).toInt(), 123456);
    toggle2.click();
    settings.setValue("Serial_second/Port", "COM8");
    settings.sync();
    another.setDevice(&second);
    MessageCloser closer;
    toggle2.click();
    QVERIFY(first.isConnected() && !second.isConnected());
    QCOMPARE(closer.count, 1);
    QVERIFY(closer.message.contains("COM8"));
}

void NormalizedDisplayTest::legacyButtonFrames() {
    auto& manager = CommunicationManager::instance();
    QVERIFY(manager.uiProtocolId().isEmpty());
    CapturePort power("POWER_PORT"), ante("ANTE_PORT"), vf("VF_PORT");
    powerCtrl powerPage;
    AnteCtrl antennaPage;
    variableFreq frequencyPage;
    auto bind = [&manager](const char* id, CapturePort& port, auto& widget) {
        manager.addDevice(id, &port);
        widget.setDevice(&port);
        port.portConnect({});
    };
    bind("Power", power, powerPage);
    bind("Ante", ante, antennaPage);
    bind("VF", vf, frequencyPage);
    auto click = [](QWidget& widget, const char* name) {
        auto* button = widget.findChild<QPushButton*>(name);
        QVERIFY(button);
        button->click();
    };
    const char* channels[] = {"antennaModule", "vfoModule", "mainModule", "thermalModule",
                              "imuModule", "trackerModule"};
    for (int i = 0; i < 6; ++i) {
        for (bool on : {false, true}) {
            power.bytes.clear();
            click(powerPage, (QByteArray(channels[i]) + (on ? "Open" : "Close")).constData());
            auto expected = QByteArray::fromHex("1acf55aaec152535455565fc1d");
            if (on) expected[5 + i] = char(0x1a + 16 * i);
            QCOMPARE(power.bytes, expected);
        }
    }
    power.bytes.clear();
    click(powerPage, "allOpenButton");
    click(powerPage, "allCloseButton");
    QCOMPARE(power.bytes, QByteArray::fromHex("1acf55aaec1a2a3a4a5a6afc1d1acf55aaec152535455565fc1d"));

    auto set = [&antennaPage](const char* name, const QString& text) {
        antennaPage.findChild<QLineEdit*>(name)->setText(text);
    };
    for (const char* name : {"spkg_sptd", "dtd_wz", "dtd_yxsjm", "yxsjjzz_write_num",
                             "yxsjkzm_write_num", "fxjqkzm_write_num"}) set(name, "1234");
    for (const char* name : {"spkg_spkg", "yxsjjzz_write_id", "yxsjjzz_read_id",
                             "fxjqkzm_write_id", "fxjqkzm_read_id"}) set(name, "02");
    set("bszx_pl", "1234");
    set("bszx_fwj", "-2");
    set("bszx_fyj", "3");
    const char* buttons[] = {"spkg_send", "dtdyx_send", "yxsjjzz_write_send", "yxsjjzz_read_send",
        "yxsjkzm_write_send", "yxsjkzm_read_send", "fxjqkzm_write_send", "fxjqkzm_read_send", "open_uart_11"};
    const char* payloads[] = {"010101123402", "01010112341234", "021234", "02", "1234",
                              "", "021234", "02", "04d2fffe0003"};
    for (int i = 0; i < 9; ++i) {
        ante.bytes.clear();
        click(antennaPage, buttons[i]);
        const auto payload = QByteArray::fromHex(payloads[i]);
        QByteArray inner = QByteArray(1, char(i + 1)) + char(0) + char(payload.size()) + payload;
        quint8 sum = 0;
        for (char b : inner) sum += quint8(b);
        QCOMPARE(ante.bytes, QByteArray::fromHex("eb90") + inner + char(sum) + QByteArray::fromHex("146f"));
    }
    frequencyPage.findChild<QTextEdit*>("serialSendData")->setPlainText("19500");
    click(frequencyPage, "serialSendButton");
    QCOMPARE(vf.bytes, QByteArray::fromHex("5a014c2ca5"));
    QCOMPARE(frequencyPage.findChild<QTextEdit*>("serialTxDisplay")->toPlainText(), QString("5"));
}

void NormalizedDisplayTest::unchangedSnapshotPreservesSelection() {
    MainWindow window;
    auto* wave = page(window, "tabWaveControl");
    auto state = sample().wave.value();
    StatusDisplay::wave(wave, state);
    auto* edit = wave->findChild<QLineEdit*>("leFeedbackAzimuth1");
    edit->selectAll();
    auto* led = wave->findChild<QLabel*>("indicatorRx1Beam1");
    const auto unchangedTip = led->toolTip();
    state.rx_state[1][1] = 2;
    StatusDisplay::wave(wave, state);
    QVERIFY(edit->hasSelectedText());
    QCOMPARE(led->toolTip(), unchangedTip);
    QCOMPARE(wave->findChild<QLabel*>("indicatorRx2Beam2")->property("statusCode").toInt(), 2);
}

void NormalizedDisplayTest::leoEphemerisClock() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile file(directory.filePath("test.eph"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("2026.12.12 08:00:20 3 12\n"
               "bad line\n2026.12.12 08:00:01 nan 70\n"
               "2026.12.12 08:00:10 200 89\n"
               "2026.12.12 08:00:00 359 10\n"
               "2026.12.12 08:00:10 1 20\n"
               "2026.12.12 08:00:17 358 11\n");
    file.close();
    MainWindow window;
    auto* low = window.findChild<LEOTrackPage*>("tab_leoTrack");
    auto* indicator = low->findChild<DirectionIndicator*>();
    QVERIFY(indicator);
    QVERIFY(indicator->findChildren<QPushButton*>().isEmpty());
    window.findChild<QTabWidget*>("mainTabWidget")->setCurrentWidget(low);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    QCoreApplication::processEvents();
    auto label = [indicator](const char* name) { return indicator->findChild<QLabel*>(name)->text(); };
    auto at = [low](qint64 offset) {
        const auto base = QDateTime(QDate(2026,12,12), QTime(0,0), Qt::UTC).toMSecsSinceEpoch();
        QVERIFY(QMetaObject::invokeMethod(low, "refreshAt", Qt::DirectConnection, Q_ARG(qint64, base + offset)));
    };
    QVERIFY(low->loadEphFile(file.fileName()));
    QCOMPARE(value(low, "editStartAzimuth"), QString("359.000"));
    QCOMPARE(value(low, "editEndAzimuth"), QString("3.000"));
    QCOMPARE(value(low, "editTimeInterval"), QString("20"));
    QCOMPARE(value(low, "editPitchRangeMax"), QString("20.000"));

    at(-1000);
    QCOMPARE(label("directionStage"), QStringLiteral("等待开始"));
    QCOMPARE(value(low, "editCountdown"), QString("1000"));
    QCOMPARE(value(low, "editProcessPitch"), QString("--"));
    at(0);
    QCOMPARE(value(low, "editCountdown"), QString("0"));
    QCOMPARE(value(low, "editProcessPitch"), QString("10.000"));
    QCOMPARE(label("azimuthDelta"), QString("--"));
    at(9999);
    QCOMPARE(value(low, "editProcessAzimuth"), QString("359.000"));
    at(10000);
    QCOMPARE(value(low, "editBeijingTime"), QString("2026-12-12 08:00:10.000"));
    QCOMPARE(value(low, "editCountdown"), QString("-10000"));
    QCOMPARE(value(low, "editProcessPitch"), QString("20.000"));
    QCOMPARE(label("azimuthDelta"), QStringLiteral("+2.000°"));
    QCOMPARE(label("turnDirection"), QStringLiteral("向右 · 顺时针"));
    QCOMPARE(label("tiltDirection"), QStringLiteral("向上"));
    const auto output = qEnvironmentVariable("UI_REVIEW_DIR");
    if (!output.isEmpty()) {
        QDir().mkpath(output);
        QVERIFY(low->findChild<QWidget*>("groupDirectionStatus")->grab().save(output + "/direction.png"));
    }
    at(18750);
    QCOMPARE(value(low, "editProcessAzimuth"), QString("358.000"));
    QCOMPARE(label("azimuthDelta"), QStringLiteral("-3.000°"));
    QCOMPARE(label("turnDirection"), QStringLiteral("向左 · 逆时针"));
    QCOMPARE(label("tiltDirection"), QStringLiteral("向下"));
    at(20999);
    QCOMPARE(value(low, "editProcessPitch"), QString("12.000"));
    at(21000);
    QCOMPARE(label("directionStage"), QStringLiteral("星历已结束"));
    QCOMPARE(value(low, "editProcessPitch"), QString("--"));
    QCOMPARE(label("azimuthDelta"), QString("--"));
    low->findChild<QPushButton*>("btnClearFile")->click();
    QCOMPARE(value(low, "editPitchRangeMax"), QString("--"));
    QCOMPARE(value(low, "editCountdown"), QString("--"));
    QCOMPARE(label("directionStage"), QStringLiteral("等待指向数据"));

    // A live clock must start automatically without a playback button.
    const auto now = QDateTime::currentDateTimeUtc().toOffsetFromUtc(8 * 3600);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    for (int i = -5; i < 20; ++i)
        file.write(now.addSecs(i).toString("yyyy.MM.dd HH:mm:ss").toLatin1() + " 15 " + QByteArray::number(i) + "\n");
    file.close();
    QVERIFY(low->loadEphFile(file.fileName()));
    const auto pitch = value(low, "editProcessPitch");
    QVERIFY(pitch != "--");
    QTRY_VERIFY_WITH_TIMEOUT(value(low, "editProcessPitch") != pitch, 2500);
    QCOMPARE(label("turnDirection"), QStringLiteral("保持"));
    QCOMPARE(label("elevationDelta"), QStringLiteral("+1.000°"));
    low->findChild<QPushButton*>("btnRealtime")->click();
    QCOMPARE(value(low, "editStartAzimuth"), QString("--"));
    low->applySnapshot(*sample().leo);
    QVERIFY(low->loadEphFile(file.fileName()));
    low->findChild<QPushButton*>("btnClearFile")->click();
    QCOMPARE(value(low, "editStartAzimuth"), QString("-1.000"));
    QCOMPARE(value(low, "editTimeInterval"), QString("10"));
}

void NormalizedDisplayTest::leoFileReplay() {
    QTemporaryDir temp;
    QFile file(temp.filePath("past.eph"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("2000.01.01 08:00:00 359 10\n"
               "2000.01.01 08:00:01 1 11\n"
               "2000.01.01 08:00:03 2 9\n");
    file.close();

    LEOTrackPage low;
    low.setAttribute(Qt::WA_DontShowOnScreen);
    low.show();
    auto* replay = low.findChild<QPushButton*>("btnReplay");
    auto* live = low.findChild<QPushButton*>("btnRealtime");
    auto* indicator = low.findChild<DirectionIndicator*>();
    auto* motion = indicator->findChild<QVariantAnimation*>();
    auto* stage = low.findChild<QLabel*>("directionStage");
    QVERIFY(replay && live && motion && stage);
    QVERIFY(!replay->isEnabled());
    QVERIFY(low.loadEphFile(file.fileName()));
    QCOMPARE(stage->text(), QStringLiteral("星历已结束"));
    QCOMPARE(motion->state(), QAbstractAnimation::Stopped);
    QVERIFY(replay->isEnabled());
    replay->click();
    QCOMPARE(value(&low, "editProcessAzimuth"), QString("359.000"));
    QCOMPARE(low.findChild<QLabel*>("labelBeijingTime")->text(), QStringLiteral("回放时间"));
    QTRY_COMPARE_WITH_TIMEOUT(value(&low, "editProcessAzimuth"), QString("1.000"), 2000);
    QCOMPARE(motion->state(), QAbstractAnimation::Running);
    QCOMPARE(low.findChild<QLabel*>("azimuthDelta")->text(), QStringLiteral("+2.000°"));
    motion->setCurrentTime(100);
    const auto before = indicator->grab().toImage();
    motion->setCurrentTime(500);
    QVERIFY(indicator->grab().toImage() != before);
    QTRY_COMPARE_WITH_TIMEOUT(motion->state(), QAbstractAnimation::Stopped, 1000);
    QTRY_VERIFY_WITH_TIMEOUT(value(&low, "editCountdown").toInt() <= 1000, 2000);
    QCOMPARE(motion->state(), QAbstractAnimation::Stopped); // no new sample at second 2
    QTRY_COMPARE_WITH_TIMEOUT(value(&low, "editCountdown"), QString("0"), 2000);
    QCOMPARE(value(&low, "editProcessPitch"), QString("9.000"));
    QCOMPARE(low.findChild<QLabel*>("tiltDirection")->text(), QStringLiteral("向下"));
    QTest::qWait(1100);
    QCOMPARE(value(&low, "editBeijingTime"), QString("2000-01-01 08:00:03.000"));
    replay->click();
    QCOMPARE(value(&low, "editProcessPitch"), QString("10.000"));
    auto first = *sample().leo;
    low.applySnapshot(first);
    first.stage_pointing[1].azimuth_deg = 135.0f;
    low.applySnapshot(first); // While replaying, keep receiving but don't repaint the file.
    QCOMPARE(value(&low, "editProcessAzimuth"), QString("359.000"));
    live->click();
    QCOMPARE(value(&low, "editProcessAzimuth"), QString("135.000"));
    QCOMPARE(low.findChild<QLabel*>("labelBeijingTime")->text(), QStringLiteral("北京时间"));
    QVERIFY(replay->isEnabled());
    replay->click();
    QCOMPARE(value(&low, "editProcessPitch"), QString("10.000"));
    low.findChild<QPushButton*>("btnClearFile")->click();
    QVERIFY(!replay->isEnabled());
    QCOMPARE(value(&low, "editProcessAzimuth"), QString("135.000"));
    QVERIFY(low.loadEphFile(file.fileName()));
    QCOMPARE(stage->text(), QStringLiteral("星历已结束"));
    low.applySnapshot({}); // A device disconnect must not clear the file.
    QCOMPARE(value(&low, "editStartAzimuth"), QString("359.000"));
    live->click();
    QCOMPARE(value(&low, "editProcessAzimuth"), QString("--"));
    QCOMPARE(stage->text(), QStringLiteral("等待指向数据"));
    QVERIFY(value(&low, "editBeijingTime") != "--");
}

void NormalizedDisplayTest::leoRemoteSamples() {
    LEOTrackPage low;
    auto label = [&low](const char* name) { return low.findChild<QLabel*>(name)->text(); };
    LeoViewData data{};
    data.stage_pointing = {{{2.0f, 3.0f}, {5.0f, 1.0f}, {1.0f, 358.0f}}};
    low.applySnapshot(data);
    QCOMPARE(label("azimuthDelta"), QString("--"));
    data.stage_pointing[1] = {5.0001f, 181.0f};
    low.applySnapshot(data);
    QCOMPARE(label("turnDirection"), QStringLiteral("方向未定"));
    QCOMPARE(label("tiltDirection"), QStringLiteral("保持"));
    data.stage_pointing[1] = {std::numeric_limits<float>::quiet_NaN(), -179.0f};
    low.applySnapshot(data);
    QCOMPARE(label("turnDirection"), QStringLiteral("保持"));
    QCOMPARE(label("elevationDelta"), QString("--"));
    data.start_utc_unix_ms = 123;
    data.stage_pointing[1] = {5.0f, 12.0f};
    low.applySnapshot(data);
    QCOMPARE(label("azimuthDelta"), QString("--"));
    low.applySnapshot({});
    QCOMPARE(label("turnDirection"), QString());
    QCOMPARE(value(&low, "editProcessPitch"), QString("--"));
}

void NormalizedDisplayTest::leoSerialReports() {
    QFile vectors(QFINDTESTDATA("leo-serial-7e.txt"));
    QVERIFY(vectors.open(QIODevice::ReadOnly));
    const auto first = QByteArray::fromHex(vectors.readLine());
    const auto second = QByteArray::fromHex(vectors.readLine());
    QCOMPARE(first.size(), 157);
    QCOMPARE(second.size(), 157);
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(QFile::copy(QFINDTESTDATA("leo-serial.ini"), directory.filePath("config.ini")));
    struct Restore { QString old = QDir::currentPath(); ~Restore() { QDir::setCurrent(old); } } restore;
    QVERIFY(QDir::setCurrent(directory.path()));
    MainWindow window;
    auto& manager = CommunicationManager::instance();
    auto* port = qobject_cast<SerialPort*>(manager.getDevice("LEO"));
    auto* protocol = manager.getUiProtocol("LEO");
    QVERIFY(port && protocol);
    auto* low = page(window, "tab_leoTrack");
    QSignalSpy ack(protocol, &UiBusinessProtocol::responseReady);
    QSignalSpy errors(protocol, &UiBusinessProtocol::protocolError);
    // Inject bytes at the serial receiver boundary without opening a physical port.
    auto receive = [port](const QByteArray& bytes) { port->dataReceived(port->instanceId(), bytes); };
    receive("359 10\n");
    receive(first.left(60));
    QCOMPARE(ack.count(), 0);
    QCOMPARE(value(low, "editProcessPitch"), QString("--"));
    receive(first.mid(60));
    QCOMPARE(ack.count(), 1);
    QTRY_COMPARE(value(low, "editSatelliteName"), QString("LEO-TEST"));
    QCOMPARE(value(low, "editProcessPitch"), QString("10.000"));
    QCOMPARE(value(low, "editProcessAzimuth"), QString("359.000"));
    auto damaged = second;
    damaged[damaged.size()-2] = 0;
    receive(damaged);
    QCOMPARE(errors.count(), 1);
    QCOMPARE(ack.count(), 1);
    QCOMPARE(value(low, "editProcessPitch"), QString("10.000"));
    receive(second);
    QTRY_COMPARE(value(low, "editProcessPitch"), QString("20.000"));
    QCOMPARE(value(low, "editProcessAzimuth"), QString("1.000"));
    QCOMPARE(low->findChild<QLabel*>("azimuthDelta")->text(), QStringLiteral("+2.000°"));
    QCOMPARE(low->findChild<QLabel*>("elevationDelta")->text(), QStringLiteral("+10.000°"));
    QCOMPARE(ack.count(), 2);
    port->connectStatus(port->instanceId(), false, {});
    QTRY_COMPARE(value(low, "editProcessPitch"), QString("--"));
    receive(first + second);
    QTRY_COMPARE(value(low, "editProcessPitch"), QString("20.000"));
    QCOMPARE(ack.count(), 4);
}

void NormalizedDisplayTest::tabCaptionsFit() {
    MainWindow window;
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1342, 680);
    window.show();
    auto* main = window.findChild<QTabWidget*>("mainTabWidget");
    QCOMPARE(main->tabText(main->count() - 1), QStringLiteral("卫星信号接收机"));
    for (auto* tabs : window.findChildren<QTabWidget*>()) {
        auto* bar = tabs->tabBar();
        QCOMPARE(bar->elideMode(), Qt::ElideNone);
        QVERIFY(bar->usesScrollButtons());
        for (int i = 0; i < tabs->count(); ++i) {
            const int before = bar->tabRect(i).width();
            tabs->setCurrentIndex(i);
            QCoreApplication::processEvents();
            QCOMPARE(bar->tabRect(i).width(), before);
            QVERIFY2(before >= bar->fontMetrics().horizontalAdvance(bar->tabText(i)) + 24,
                     qPrintable(bar->tabText(i)));
        }
        const auto output = qEnvironmentVariable("UI_REVIEW_DIR");
        if (tabs == main && !output.isEmpty()) {
            QDir().mkpath(output);
            QVERIFY(bar->grab().save(output + "/tabs.png"));
        }
    }
}

void NormalizedDisplayTest::initialMissingAndIdle() {
    MainWindow window;
    QVERIFY(window.receiver()->isRunning());
    QSignalSpy spy(window.receiver(), &ReceivePlaceholder::snapshotReady);
    QCOMPARE(window.findChild<QLabel*>("powerStatus")->text(), QStringLiteral("--"));
    QCOMPARE(value(page(window, "tab_8"), "antennaModuleVoltage"), QStringLiteral("--"));
    QCOMPARE(value(page(window, "tab_7"), "editPositionAccuracy"), QStringLiteral("--"));
    QCOMPARE(value(page(window, "tabHighOrbitStarTracking"), "leChannel8UpFreq"), QStringLiteral("--"));
    QTest::qWait(25); QCOMPARE(spy.count(), 0);
}
void NormalizedDisplayTest::allPagesAndArrayEndpoints() {
    MainWindow window; auto data = sample();
    window.receiver()->submitDecodedSnapshot(data);
    auto* p = page(window, "tab_8");
    QTRY_COMPARE(value(p, "antennaModuleVoltage"), QStringLiteral("0.00"));
    QCOMPARE(value(p, "trackerModuleVoltage"), QStringLiteral("17.00"));
    QCOMPARE(value(p, "trackerModuleCurrent"), QStringLiteral("5.25"));
    QCOMPARE(value(p, "power_temp"), QStringLiteral("-5.5")); QCOMPARE(boundEdits(p), 14);
    auto* n = page(window, "tab_7");
    QCOMPARE(boundEdits(n), 26);
    QCOMPARE(value(n, "editLongitude"), QStringLiteral("116.1234567"));
    QCOMPARE(value(n, "editLatitude"), QStringLiteral("-39.7654321"));
    QCOMPARE(value(n, "editNavTimeMs"), QStringLiteral("9007199254740993"));
    QCOMPARE(value(n, "editBeijingUtc"), QStringLiteral("1970-01-01 08:00:00.000"));
    QCOMPARE(value(n, "editWeekMs"), QStringLiteral("123456789"));
    QCOMPARE(value(n, "editPositionAccuracy"), QStringLiteral("0.125"));
    QCOMPARE(value(n, "editSpeedUp"), QStringLiteral("11.250"));
    QCOMPARE(value(n, "editHeave"), QStringLiteral("-1234"));
    QCOMPARE(value(n, "editRoll"), QStringLiteral("-12.346"));
    QCOMPARE(value(page(window, "tab_9"), "ante_recv_type"), QStringLiteral("0XFE"));
    auto* w = page(window, "tabWaveControl");
    QCOMPARE(boundEdits(w), 40); QCOMPARE(boundLeds(w), 175);
    QCOMPARE(value(w, "leFeedbackAzimuth1"), QStringLiteral("0.125"));
    QCOMPARE(value(w, "leFeedbackPitch8"), QStringLiteral("-7.500"));
    QCOMPARE(w->findChild<QLabel*>("indicatorRx12Beam8")->property("statusCode").toInt(), 58);
    QCOMPARE(w->findChild<QLabel*>("indicatorTx8Beam8")->property("statusCode").toInt(), 84);
    QVERIFY(w->findChild<QLabel*>("indicatorStatusSuccessMain")->property("active").toBool());
    QVERIFY(w->findChild<QLabel*>("indicatorSubFail")->property("active").toBool());
    auto* h = page(window, "tabHighOrbitStarTracking");
    QCOMPARE(boundEdits(h), 74); QCOMPARE(boundLeds(h), 64);
    QCOMPARE(value(h, "leChannel1UpFreq"), QStringLiteral("28123456789"));
    QCOMPARE(value(h, "leChannel8DownFreq"), QStringLiteral("19123456796"));
    QCOMPARE(value(h, "leTxBeam8OffAxis"), QStringLiteral("11.500"));
    QCOMPARE(value(h, "leConvertedOffAxis"), QStringLiteral("4.500"));
    auto* r = page(window, "tabSatelliteSignalReceiver");
    QCOMPARE(boundEdits(r), 9); QCOMPARE(value(r, "le_detect_query_rolloff"), QStringLiteral("0.35"));
    QVERIFY(r->findChild<QRadioButton*>("rb_work_beacon")->isChecked());
    QVERIFY(r->findChild<QRadioButton*>("rb_voltage_off")->isChecked());
    auto* home = page(window, "tab_1");
    QCOMPARE(boundEdits(home), 24);
    QCOMPARE(home->findChild<QLabel*>("powerStatus")->text(), QStringLiteral("未知"));
    QCOMPARE(home->findChild<QLabel*>("mainControlStatus")->text(), QString("--"));
    QCOMPARE(value(home, "homeIf1_1"), QStringLiteral("28123456789"));
    QCOMPARE(value(home, "homeIf8_2"), QStringLiteral("19123456796"));
    QCOMPARE(value(home, "longitudeEdit"), value(n, "editLongitude"));
    auto* leo = page(window, "tab_leoTrack");
    QCOMPARE(boundEdits(leo), 16); QCOMPARE(value(leo, "editSatelliteName"), QStringLiteral("卫星A"));
    QCOMPARE(value(leo, "editTimeInterval"), QStringLiteral("10"));
    QCOMPARE(value(leo, "editEndAzimuth"), QStringLiteral("-3.000"));

    const auto output = qEnvironmentVariable("UI_REVIEW_DIR");
    if (output.isEmpty()) return;
    QDir().mkpath(output);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    auto* tabs = window.findChild<QTabWidget*>("mainTabWidget");
    for (int i = 0; i < tabs->count(); ++i) {
        tabs->setCurrentIndex(i);
        QCoreApplication::processEvents();
        QVERIFY(window.grab().save(output + "/" + QString::number(i) + ".png"));
    }
    qDebug() << "Window size / minimum" << window.size() << window.minimumSizeHint();
    auto* scroll = window.findChild<QScrollArea*>("scrollHighOrbitPage");
    qDebug() << "High orbit horizontal overflow" << scroll->horizontalScrollBar()->maximum();
    tabs->setCurrentWidget(w);
    QCoreApplication::processEvents();
    QElapsedTimer timer;
    timer.start();
    for (int i = 0; i < 100; ++i) {
        data.wave->rx_state[0][0] = i % 3;
        StatusDisplay::wave(w, *data.wave);
    }
    qDebug() << "100 wave updates ms" << timer.elapsed();
    window.resize(1342, 680);
    tabs->setCurrentIndex(1);
    QCoreApplication::processEvents();
    qDebug() << "Compact window" << window.size();
    QVERIFY(window.grab().save(output + "/compact.png"));
}
void NormalizedDisplayTest::missingValuesAndUnknownEnums() {
    MainWindow window; window.receiver()->submitDecodedSnapshot(sample());
    auto* p = page(window, "tab_8"); QTRY_COMPARE(value(p, "power_temp"), QStringLiteral("-5.5"));
    DisplaySnapshot update; update.power.emplace();
    update.power->channels[0].current_a = std::numeric_limits<float>::quiet_NaN();
    update.navigation.emplace().position_complete = 0xFE;
    update.signal_receiver.emplace().work_mode = 0xFE;
    update.high_orbit.emplace().rx_beams[0].power_state = 0xFE; // Unknown codes remain neutral; draft now defines 1 as normal.
    window.receiver()->submitDecodedSnapshot(update);
    QTRY_COMPARE(value(p, "antennaModuleVoltage"), QStringLiteral("--"));
    QCOMPARE(value(p, "antennaModuleCurrent"), QStringLiteral("--"));
    QCOMPARE(value(page(window, "tab_7"), "editWeekMs"), QStringLiteral("--"));
    QCOMPARE(page(window, "tab_7")->findChild<QLabel*>("labelStatusIncomplete")->text(), QStringLiteral("0XFE"));
    QVERIFY(!page(window, "tabSatelliteSignalReceiver")->findChild<QRadioButton*>("rb_work_detect")->isChecked());
    QVERIFY(!page(window, "tabSatelliteSignalReceiver")->findChild<QRadioButton*>("rb_work_beacon")->isChecked());
    QVERIFY(page(window, "tabHighOrbitStarTracking")->findChild<QLabel*>("ledRxBeam1Power")->styleSheet().contains("#9E9E9E"));
    // A group absent from the update retains its prior values.
    QCOMPARE(value(page(window, "tabWaveControl"), "leFeedbackAzimuth1"), QStringLiteral("0.125"));
}
void NormalizedDisplayTest::settingsDoNotBecomeReadback() {
    MainWindow window;
    auto* vf = page(window, "tab_6");
    vf->findChild<QTextEdit*>("serialSendData")->setPlainText("28225");
    vf->findChild<QComboBox*>("serialSendDataCMD")->setCurrentIndex(1);
    auto* h = page(window, "tabHighOrbitStarTracking");
    h->findChild<QLineEdit*>("leIfChannel")->setText("1");
    h->findChild<QLineEdit*>("leIfUpFreq")->setText("123");
    h->findChild<QLineEdit*>("leIfDownFreq")->setText("456");
    h->findChild<QPushButton*>("btnIfSet")->click();
    QCOMPARE(value(h, "leChannel1UpFreq"), QStringLiteral("--"));
    QVERIFY(!h->findChild<QLabel*>("ledChannel1Status")->property("active").toBool());
    auto* r = page(window, "tabSatelliteSignalReceiver");
    r->findChild<QLineEdit*>("le_beacon_set_freq")->setText("999");
    window.receiver()->submitDecodedSnapshot(sample());
    QTRY_COMPARE(value(r, "le_beacon_query_freq"), QStringLiteral("123.5"));
    QCOMPARE(value(r, "le_beacon_set_freq"), QStringLiteral("999"));
    QCOMPARE(vf->findChild<QTextEdit*>("serialSendData")->toPlainText(), QStringLiteral("28225"));
    QCOMPARE(vf->findChild<QComboBox*>("serialSendDataCMD")->currentIndex(), 1);
}
void NormalizedDisplayTest::legacySignalsCannotOverwrite() {
    MainWindow window; window.receiver()->submitDecodedSnapshot(sample());
    auto* p = page(window, "tab_8"); QTRY_COMPARE(value(p, "antennaModuleVoltage"), QStringLiteral("0.00"));
    PowerProtocol::PowerStatusFrame legacy{}; legacy.channels[0].voltage = 9999;
    CommunicationManager::instance().getPowerProtocol()->powerStatusReceived(legacy);
    QCOMPARE(value(p, "antennaModuleVoltage"), QStringLiteral("0.00"));
}
void NormalizedDisplayTest::receiverLifecycle() {
    ReceivePlaceholder receiver;
    QSignalSpy spy(&receiver, &ReceivePlaceholder::snapshotReady);
    bool deliveredOnGui = false;
    connect(&receiver, &ReceivePlaceholder::snapshotReady, this,
        [&deliveredOnGui] { deliveredOnGui = QThread::currentThread() == qApp->thread(); });
    receiver.submitDecodedSnapshot(sample()); QTest::qWait(10); QCOMPARE(spy.count(), 0);
    receiver.start(); receiver.start(); QVERIFY(receiver.isRunning());
    receiver.submitDecodedSnapshot(sample()); QTRY_COMPARE(spy.count(), 1); QVERIFY(deliveredOnGui);
    receiver.stop(); receiver.stop(); QVERIFY(!receiver.isRunning());
    spy.clear(); receiver.start(); receiver.submitDecodedSnapshot(sample()); receiver.stop();
    receiver.start(); QTest::qWait(25); QCOMPARE(spy.count(), 0); // No stale run output.
    receiver.submitDecodedSnapshot(sample()); QTRY_COMPARE(spy.count(), 1);
    receiver.stop(); receiver.submitDecodedSnapshot(sample()); QTest::qWait(10); QCOMPARE(spy.count(), 1);
}
void NormalizedDisplayTest::destroyWithQueuedInput() {
    for (int i = 0; i < 3; ++i) {
        QPointer<MainWindow> window = new MainWindow;
        window->receiver()->submitDecodedSnapshot(sample());
        delete window.data(); QVERIFY(window.isNull());
        QCoreApplication::processEvents();
    }
}
void NormalizedDisplayTest::configuredStandardSources() {
    QTemporaryDir configDirectory;
    QVERIFY(configDirectory.isValid());
    struct RestoreDirectory {
        QString previous = QDir::currentPath();
        ~RestoreDirectory() { QDir::setCurrent(previous); }
    } restore;
    QVERIFY(QDir::setCurrent(configDirectory.path()));
    auto& manager = CommunicationManager::instance();
    for (const QString& transport : {QStringLiteral("serial"), QStringLiteral("tcp"), QStringLiteral("udp")}) {
        const QString id = transport == QStringLiteral("serial") ? QStringLiteral("Ante") :
            transport == QStringLiteral("tcp") ? QStringLiteral("TerminalTCP") : QStringLiteral("TerminalUDP");
        {
            QSettings config(QStringLiteral("config.ini"), QSettings::IniFormat);
            config.setValue("TerminalModem/DeviceId", id);
            config.setValue("TerminalModem/Transport", transport);
            config.setValue("TerminalModem/Mode", "standard");
            config.sync();
        }
        {
            MainWindow window;
            auto* device = manager.getDevice(id);
            QVERIFY(device);
            QVERIFY(!device->isConnected());
            QVERIFY(manager.getStandardProtocol(id));
            if (transport == QStringLiteral("serial")) QVERIFY(qobject_cast<SerialPort*>(device));
            else if (transport == QStringLiteral("tcp")) QVERIFY(qobject_cast<Tcp*>(device));
            else QVERIFY(qobject_cast<Udp*>(device));
            QSignalSpy frames(&manager, &CommunicationManager::standardFrameReceived);
            device->dataReceived(device->instanceId(), QByteArray::fromHex("7e000783020400004c2c017e"));
            QCOMPARE(frames.size(), 1);
            QCOMPARE(frames.at(0).at(0).toString(), id);
        }
        QVERIFY(!manager.getDevice(id));
        QVERIFY(!manager.getStandardProtocol(id));
    }
}
void NormalizedDisplayTest::networkConfigurationFields() {
    TcpConfigDialog dialog;
    QCOMPARE(dialog.transport(),QString("tcp"));
    QVERIFY(!dialog.findChild<QLineEdit*>("lineEditLocalIP")->isEnabled());
    dialog.setCurrentConfig("127.0.0.1",12000,true,"udp","127.0.0.1",0);
    QCOMPARE(dialog.transport(),QString("udp")); QCOMPARE(dialog.localPort(),0);
    QVERIFY(dialog.findChild<QLineEdit*>("lineEditLocalIP")->isEnabled());
    QVERIFY(!dialog.findChild<QLabel*>("labelHint"));
    dialog.show(); QTest::qWait(20);
    const QString output=qEnvironmentVariable("UI_REVIEW_DIR");
    if (!output.isEmpty()) {
        QDir().mkpath(output);
        QVERIFY(dialog.grab().save(output+"/udp_config.png"));
    }
    dialog.findChild<QLineEdit*>("lineEditPort")->setText("65536");
    MessageCloser closer;
    dialog.findChild<QPushButton*>("okButton")->click();
    QCOMPARE(closer.count,1); QVERIFY(dialog.isVisible());
    dialog.setCurrentConfig("localhost",8080,false);
    QCOMPARE(dialog.transport(),QString("tcp")); QVERIFY(!dialog.hexDisplay());
    QVERIFY(!dialog.findChild<QLineEdit*>("lineEditLocalPort")->isEnabled());
}
namespace {
void configureNetwork(QWidget* page, const QString& transport, int port) {
    page->findChild<QPushButton*>(transport == "udp" ? "useUdp" : "useTcp")->click();
    QTimer::singleShot(0, page, [page, transport, port] {
        auto* dialog = page->findChild<TcpConfigDialog*>();
        QVERIFY(dialog);
        if (dialog->transport() != transport) {
            dialog->reject();
            QFAIL("wrong transport");
        }
        dialog->findChild<QLineEdit*>("lineEditIP")->setText("127.0.0.1");
        dialog->findChild<QLineEdit*>("lineEditPort")->setText(QString::number(port));
        dialog->findChild<QLineEdit*>("lineEditLocalIP")->setText("127.0.0.1");
        dialog->findChild<QLineEdit*>("lineEditLocalPort")->setText("0");
        dialog->findChild<QPushButton*>("okButton")->click();
    });
    page->findChild<QPushButton*>("tcpConfigButton")->click();
}
}

void NormalizedDisplayTest::networkPanelLoopback() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    struct Restore { QString old = QDir::currentPath(); ~Restore() { QDir::setCurrent(old); } } restore;
    QVERIFY(QDir::setCurrent(temp.path()));
    MainWindow window; auto* vf=page(window,"tab_6");
    auto& manager=CommunicationManager::instance();
    auto* udp=qobject_cast<Udp*>(manager.getDevice("VF_UDP"));
    auto* tcp=qobject_cast<Tcp*>(manager.getDevice("VF_TCP"));
    QVERIFY(udp && tcp); QVERIFY(!udp->isConnected() && !tcp->isConnected());
    QUdpSocket peer;
    QVERIFY(peer.bind(QHostAddress(QHostAddress::LocalHost),quint16(0)));
    configureNetwork(vf, "udp", peer.localPort());
    QCOMPARE(vf->findChild<QTextEdit*>("tcpLogDisplay")->toPlainText(),QString());
    vf->findChild<QPushButton*>("tcpConnectButton")->click();
    QVERIFY(udp->isConnected()); QVERIFY(!tcp->isConnected());
    QVERIFY(!vf->findChild<QPushButton*>("tcpConfigButton")->isEnabled());
    peer.writeDatagram("PING",QHostAddress::LocalHost,udp->localPort());
    QTRY_COMPARE(vf->findChild<QTextEdit*>("rx_display_tcp")->toPlainText(),QString("4"));
    vf->findChild<QLineEdit*>("tcpSendDataEdit")->setText("41 42");
    vf->findChild<QPushButton*>("tcpSendButton")->click();
    QTRY_VERIFY(peer.hasPendingDatagrams()); QCOMPARE(peer.receiveDatagram().data(),QByteArray("AB"));
    QCOMPARE(vf->findChild<QTextEdit*>("tx_display_tcp")->toPlainText(),QString("2"));
    vf->findChild<QPushButton*>("tcpConnectButton")->click(); QVERIFY(!udp->isConnected());
    vf->findChild<QPushButton*>("tcpClearLogButton")->click();
    vf->findChild<QPushButton*>("rxtx_clear_tcp")->click();
    vf->findChild<QPushButton*>("tcpClearTxDataButton")->click();
    QCOMPARE(vf->findChild<QTextEdit*>("tcpLogDisplay")->toPlainText(),QString());
    QCOMPARE(vf->findChild<QTextEdit*>("rx_display_tcp")->toPlainText(),QString("0"));
    QCOMPARE(vf->findChild<QLineEdit*>("tcpSendDataEdit")->text(),QString());
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost,0));
    configureNetwork(vf, "tcp",server.serverPort()); vf->findChild<QPushButton*>("tcpConnectButton")->click();
    QTRY_VERIFY(server.hasPendingConnections()); QTRY_VERIFY(tcp->isConnected());
    QScopedPointer<QTcpSocket> connection(server.nextPendingConnection());
    vf->findChild<QLineEdit*>("tcpSendDataEdit")->setText("43 44");
    vf->findChild<QPushButton*>("tcpSendButton")->click();
    QTRY_VERIFY(connection->bytesAvailable()>=2); QCOMPARE(connection->readAll(),QByteArray("CD"));
    connection->write("TCP"); connection->flush();
    QTRY_COMPARE(vf->findChild<QTextEdit*>("rx_display_tcp")->toPlainText(),QString("3"));
    vf->findChild<QPushButton*>("tcpConnectButton")->click(); QTRY_VERIFY(!tcp->isConnected());
}
void NormalizedDisplayTest::onlyActualErrorsPrompt() {
    MainWindow window;
    QVERIFY(!window.findChild<QLabel*>("labelDirectionHint"));
    QVERIFY(page(window,"tabHighOrbitStarTracking")->findChild<QPushButton*>("btnIfSet")->toolTip().isEmpty());
    MessageCloser closer;
    auto& manager=CommunicationManager::instance();
    for (const auto& id : {"VF","LEO","Navi","Power","Ante","Wave"}) {
        auto* device=manager.getDevice(id);
        device->connectStatus(device->instanceId(),true,{});
        device->connectStatus(device->instanceId(),false,{});
        QCOMPARE(closer.count,0);
    }
    QCOMPARE(closer.count,0);
    auto* device=manager.getDevice("Navi");
    device->connectStatus(device->instanceId(),false,"fixture open failed");
    QCOMPARE(closer.count,1); QCOMPARE(closer.message,QString("fixture open failed"));
}
void NormalizedDisplayTest::businessProtocolButtons_data() {
    QTest::addColumn<QString>("shell");QTest::newRow("standard")<<QString("standard");QTest::newRow("custom")<<QString("custom");
}
void NormalizedDisplayTest::businessProtocolButtons() {
    QFETCH(QString,shell);using P=UiBusinessProtocol;const auto framing=shell=="standard"?P::Shell::Standard:P::Shell::Custom;
    QTemporaryDir directory;QVERIFY(directory.isValid());
    struct Restore{QString old=QDir::currentPath();~Restore(){QDir::setCurrent(old);}}restore;QVERIFY(QDir::setCurrent(directory.path()));
    {QSettings config("config.ini",QSettings::IniFormat);config.setValue("UiProtocol/DeviceId","VF_UDP");config.setValue("UiProtocol/Shell",shell);config.sync();}
    MainWindow window;auto& manager=CommunicationManager::instance();QCOMPARE(manager.uiDevice(3),QString("VF_UDP"));
    QCOMPARE(manager.uiDevice(5), QString("Power"));
    MessageCloser unexpected;
    QUdpSocket peer;
    QVERIFY(peer.bind(QHostAddress(QHostAddress::LocalHost),quint16(0)));
    auto* networkPage = page(window,"tab_6");
    configureNetwork(networkPage, "udp", peer.localPort());
    networkPage->findChild<QPushButton*>("tcpConnectButton")->click();
    QTRY_VERIFY(peer.hasPendingDatagrams());const auto initial=peer.receiveDatagram().data();
    QCOMPARE(networkPage->findChild<QTextEdit*>("tx_display_tcp")->toPlainText().toLongLong(),qint64(initial.size()));
    auto* power=page(window,"tab_8");auto* ante=page(window,"tab_9");auto* high=page(window,"tabHighOrbitStarTracking");
    auto* wave=page(window,"tabWaveControl");auto* receiver=page(window,"tabSatelliteSignalReceiver");auto* vf=page(window,"tab_6");
    QMap<int, Udp*> endpoints;
    for (auto* view : {vf, power, ante, wave, high, receiver}) {
        auto* bar = view->findChild<CommunicationBar*>();
        if (view != vf) {
            configureNetwork(view, "udp", peer.localPort());
            view->findChild<QPushButton*>("tcpConnectButton")->click();
            QTRY_VERIFY(peer.hasPendingDatagrams());
            peer.receiveDatagram(); // automatic page query
        }
        auto* udp = qobject_cast<Udp*>(manager.getDevice(manager.uiDevice(bar->pageNumber())));
        QVERIFY(udp && udp->isConnected());
        endpoints.insert(bar->pageNumber(), udp);
    }
    auto set=[](QWidget* root,const char* name,const QString& text){auto* edit=root->findChild<QLineEdit*>(name);Q_ASSERT(edit);edit->setText(text);};
    auto decode=[framing](const QByteArray& wire){
        if(framing==P::Shell::Custom)return wire.mid(5,wire.size()-8);
        QByteArray raw;for(int i=1;i<wire.size()-1;++i){auto c=quint8(wire[i]);if(c==0x7D)c=quint8(wire[++i])^0x20;raw+=char(c);}return raw.mid(3,raw.size()-4);
    };
    auto reply=[&](quint8 cmd,const QByteArray& body){
        auto* target = endpoints.value(quint8(body.at(2)));
        QVERIFY(target);
        peer.writeDatagram(P::frame(framing,cmd,body,false),QHostAddress::LocalHost,target->localPort());
    };
    auto click=[&](QWidget* root,const char* button,int pageId,int key,const QByteArray& expected) {
        auto* widget=root->findChild<QPushButton*>(button);QVERIFY(widget);widget->click();QCOMPARE(unexpected.count,0);QTRY_VERIFY(peer.hasPendingDatagrams());
        const auto datagram = peer.receiveDatagram();
        QCOMPARE(datagram.senderPort(), int(endpoints[pageId]->localPort()));
        const auto packet=decode(datagram.data());QCOMPARE(quint8(packet[2]),quint8(pageId));
        QCOMPARE(packet.mid(3),QByteArray(1,char(key))+char(expected.size())+expected);
        const auto readback=pageId==6 && (key==4 || key==6 || key==8)?QByteArray::fromHex("1234"):QByteArray();
        QSignalSpy received(&manager,&CommunicationManager::uiOperationResult);
        reply(0x81,packet.left(3)+char(key)+char(1+readback.size())+char(0x20)+readback);QTRY_COMPARE(received.size(),1);
    };
    vf->findChild<QTextEdit*>("serialSendData")->setPlainText("12345");
    click(vf,"serialSendButton",3,1,QByteArray::fromHex("0100000002dfd1c040"));
    const char* channels[]={"antennaModule","vfoModule","mainModule","thermalModule","imuModule","trackerModule"};
    for(int i=0;i<6;++i)for(bool enabled:{false,true}){const auto name=QByteArray(channels[i])+(enabled?"Open":"Close");click(power,name.constData(),5,1,QByteArray(1,char(1<<i))+char(enabled?(1<<i):0));}
    click(power,"allOpenButton",5,1,QByteArray::fromHex("3f3f"));click(power,"allCloseButton",5,1,QByteArray::fromHex("3f00"));
    ante->findChild<QRadioButton*>("recv_ante_Button")->setChecked(true);ante->findChild<QComboBox*>("beam_sel")->setCurrentIndex(7);ante->findChild<QComboBox*>("subarray_sel")->setCurrentIndex(11);
    for(const auto& input:QList<QPair<const char*,QString>>{{"spkg_sptd","10"},{"spkg_spkg","01"},{"dtd_wz","10"},{"dtd_yxsjm","1234"},{"yxsjjzz_write_id","02"},{"yxsjjzz_write_num","1234"},{"yxsjjzz_read_id","02"},
        {"yxsjkzm_write_num","1234"},{"fxjqkzm_write_id","02"},{"fxjqkzm_write_num","1234"},{"fxjqkzm_read_id","02"},{"bszx_pl","100"},{"bszx_fwj","-1.25"},{"bszx_fyj","2.5"}})set(ante,input.first,input.second);
    const char* buttons[]={"spkg_send","dtdyx_send","yxsjjzz_write_send","yxsjjzz_read_send","yxsjkzm_write_send","yxsjkzm_read_send","fxjqkzm_write_send","fxjqkzm_read_send","open_uart_11"};
    const char* values[]={"01080c001001","01080c00101234","01080c021234","01080c02","01080c1234","01080c","01080c021234","01080c02","01084197d78400000000bfa0000040200000"};
    for(int i=0;i<9;++i)click(ante,buttons[i],6,i+1,QByteArray::fromHex(values[i]));
    QVERIFY(ante->findChild<QTextEdit*>("ante_recv_log")->toPlainText().contains("DATA=12 34"));QCOMPARE(value(ante,"yxsjjzz_write_num"),QString("1234"));
    for(const auto& input:QList<QPair<const char*,QString>>{{"leBeamMain","8"},{"leBeamTypeMain","1"},{"leFreqMain","100"},{"leAzimuthMain","-1.25"},{"lePitchMain","2.5"},{"leSubBeam","8"},{"leSubArray","12"},{"leSubBeamType","1"},{"leRfChannel","1024"},{"leSubSwitch","0"}})set(wave,input.first,input.second);
    click(wave,"btnSetWaveControl",7,1,QByteArray::fromHex("08014197d78400000000bfa0000040200000"));click(wave,"btnSetSubArray",7,2,QByteArray::fromHex("080c01040000"));
    set(high,"leSatelliteName",QStringLiteral("星"));set(high,"leSatelliteLongitude","116.25");set(high,"leSatelliteLatitude","-39.5");set(high,"leSatelliteHeight","35786");
    QByteArray satellite=QStringLiteral("星").toUtf8();satellite+=QByteArray(64-satellite.size(),0);satellite+=QByteArray::fromHex("405d100000000000c043c0000000000040e1794000000000");
    click(high,"btnSatelliteSet",8,1,satellite);set(high,"leBeamNo","8");set(high,"leBeamType","2");high->findChild<QComboBox*>("leWorkMode")->setCurrentIndex(4);click(high,"btnWorkModeSet",8,2,QByteArray::fromHex("080204"));
    set(high,"leIfChannel","8");set(high,"leIfUpFreq","9007199254740993");set(high,"leIfDownFreq","0");click(high,"btnIfSet",8,3,QByteArray::fromHex("0800200000000000010000000000000000"));QCOMPARE(value(high,"leChannel8UpFreq"),QString("--"));
    receiver->findChild<QRadioButton*>("rb_work_beacon")->setChecked(true);receiver->findChild<QRadioButton*>("rb_voltage_on")->setChecked(true);
    set(receiver,"le_report_period","1000");set(receiver,"le_beacon_set_freq","100");set(receiver,"le_beacon_set_capture_range","250");set(receiver,"le_beacon_set_refresh_period","1000");
    for(const auto& input:QList<QPair<const char*,QString>>{{"le_detect_set_carrier_freq","100"},{"le_detect_set_symbol_rate","10"},{"le_detect_set_search_range","250"},{"le_detect_set_rolloff","0.5"},{"le_detect_set_refresh_period","1000"}})set(receiver,input.first,input.second);
    click(receiver,"btn_work_set",9,1,QByteArray::fromHex("01"));click(receiver,"btn_voltage_set",9,2,QByteArray::fromHex("01"));click(receiver,"btn_report_set",9,3,QByteArray::fromHex("000003e8"));
    click(receiver,"btn_beacon_set",9,4,QByteArray::fromHex("4197d78400000000406f400000000000000003e8"));
    click(receiver,"btn_detect_set",9,5,QByteArray::fromHex("4197d784000000004024000000000000406f4000000000003f000000000003e8"));
    QCOMPARE(value(receiver,"le_beacon_query_freq"),QString("--"));
    for(const auto& query:QList<QPair<const char*,int>>{{"btn_work_query",0xA0},{"btn_voltage_query",0xA0},{"btn_report_query",0xA0},{"btn_beacon_query",0xA1},{"btn_detect_query",0xA2}}){
        receiver->findChild<QPushButton*>(query.first)->click();QTRY_VERIFY(peer.hasPendingDatagrams());const auto request=decode(peer.receiveDatagram().data());QCOMPARE(request.mid(3),QByteArray(1,char(query.second))+char(0));
        reply(0x83,request.left(3));
    }
    QByteArray powerRecord(58,0);powerRecord[0]=char(0x3F);powerRecord[1]=char(0xFF);powerRecord.replace(2,4,QByteArray::fromHex("41480000"));
    reply(0x84,QByteArray::fromHex("123405a03a")+powerRecord);QTRY_COMPARE(value(power,"antennaModuleVoltage"),QString("12.50"));QTRY_VERIFY(peer.hasPendingDatagrams());peer.receiveDatagram();
    QByteArray waveRecord(24,0);waveRecord[1]=2;waveRecord[3]=1;
    reply(0x84,QByteArray::fromHex("123507a018")+waveRecord);
    QTRY_VERIFY(wave->findChild<QLabel*>("indicatorWaveControlState")->styleSheet().contains("#00B400"));QTRY_VERIFY(peer.hasPendingDatagrams());peer.receiveDatagram();
    reply(0x84,QByteArray::fromHex("123607a20a0cff0001020300010203"));
    QTRY_VERIFY(wave->findChild<QLabel*>("indicatorRx12Beam3")->styleSheet().contains("#DC0000"));
    QVERIFY(wave->findChild<QLabel*>("indicatorRx12Beam4")->styleSheet().contains("#9E9E9E"));QTRY_VERIFY(peer.hasPendingDatagrams());peer.receiveDatagram();
    QVERIFY(networkPage->findChild<QTextEdit*>("tx_display_tcp")->toPlainText().toLongLong()>initial.size());
    QVERIFY(networkPage->findChild<QTextEdit*>("rx_display_tcp")->toPlainText().toLongLong()>0);
    endpoints[5]->disconnect();QTRY_COMPARE(value(power,"antennaModuleVoltage"),QString("--"));
    QVERIFY(endpoints[7]->isConnected());
    QVERIFY(wave->findChild<QLabel*>("indicatorRx12Beam3")->styleSheet().contains("#DC0000"));
    QVERIFY(!wave->findChild<QPushButton*>("btnUserCustom"));
    QVERIFY(!wave->findChild<QPushButton*>("btnDefaultProtocol"));
}

namespace {
void choose(QComboBox* combo, int index) {
    QVERIFY(combo && index >= 0 && combo->isEnabled());
    combo->setCurrentIndex(index);
    emit combo->activated(index);
}
}

void NormalizedDisplayTest::protocolRegistryAndSettings() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    struct Restore { QString old = QDir::currentPath(); ~Restore() { QDir::setCurrent(old); } } restore;
    QVERIFY(QDir::setCurrent(temp.path()));
    auto& manager = CommunicationManager::instance();
    QVERIFY(ProtocolFactory::registerProtocol<LineProtocol>("fixture-line", "Line protocol"));
    {
        MainWindow window;
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        auto* version = page(window, "tab_1")->findChild<QComboBox*>("protocolVersion");
        auto* low = page(window, "tab_leoTrack");
        auto* source = low->findChild<QComboBox*>("leoSource");
        auto* high = page(window, "tabHighOrbitStarTracking")->findChild<QComboBox*>("highSource");
        auto* port = page(window, "tab_6")->findChild<QPushButton*>("useUdp");
        QVERIFY(version && !source && !high && port);
        QCOMPARE(window.findChildren<QComboBox*>("protocolVersion").size(), 1);
        QVERIFY(!page(window, "tab_1")->findChild<SerialControls*>());
        QVERIFY(!manager.getDevice("Home"));
        choose(version, version->findData("standard"));
        QCOMPARE(manager.uiProtocolId(), QString("standard"));
        for (int number = 2; number <= 9; ++number) {
            const auto id = serialPages().value(number);
            QCOMPARE(manager.uiDevice(number), id);
            QVERIFY(qobject_cast<SerialPort*>(manager.getDevice(id)));
            QCOMPARE(manager.getUiProtocol(id)->shell(), UiBusinessProtocol::Shell::Standard);
        }
        QCOMPARE(window.findChildren<SerialControls*>().size(), 8);
        QVERIFY(manager.uiDevice(1).isEmpty());
        QVERIFY(manager.sendUiQuery(1) < 0);
        QVERIFY(low->findChild<QPushButton*>("btnRealtime")->isEnabled());
        const auto output = qEnvironmentVariable("UI_REVIEW_DIR");
        if (!output.isEmpty()) {
            QDir().mkpath(output);
            auto* tabs = window.findChild<QTabWidget*>("mainTabWidget");
            for (int index = 0; index < tabs->count(); ++index) {
                tabs->setCurrentIndex(index);
                QCoreApplication::processEvents();
                QVERIFY(window.grab().save(output + "/ports-" + QString::number(index) + ".png"));
            }
        }
        auto* leo = manager.businessProtocol("LEO");
        port->click();
        QCOMPARE(manager.businessProtocol("LEO"), leo);
        QCOMPARE(manager.uiDevice(3), QString("VF_UDP"));
        choose(version, version->findData("custom"));
        for (int number = 2; number <= 9; ++number)
            QCOMPARE(manager.getUiProtocol(manager.uiDevice(number))->shell(), UiBusinessProtocol::Shell::Custom);
        QVERIFY(low->findChild<QPushButton*>("btnRealtime")->isEnabled());
        choose(version, version->findData("fixture-line"));
        QCOMPARE(ProtocolSettings::load().protocol, QString("fixture-line"));
    }
    {
        QSettings config("config.ini", QSettings::IniFormat);
        config.setValue("UiProtocol/Shell", "standard");
        config.sync();
        MainWindow window;
        QCOMPARE(manager.uiProtocolId(), QString("fixture-line"));
        QCOMPARE(manager.uiDevice(9), QString("Receiver"));
        QCOMPARE(manager.uiDevice(3), QString("VF_UDP"));
        auto* version = window.findChild<QComboBox*>("protocolVersion");
        auto* receiver = page(window, "tabSatelliteSignalReceiver");
        // Exercise an independent text codec over a test UDP peer.
        QVERIFY(!manager.configureUiProtocol("fixture-line", {{9, "VF_UDP"}}));
        auto* udp = qobject_cast<Udp*>(manager.getDevice("Receiver_UDP"));
        QUdpSocket peer;
        QVERIFY(peer.bind(QHostAddress(QHostAddress::LocalHost), quint16(0)));
        window.findChild<QTabWidget*>("mainTabWidget")->setCurrentWidget(receiver);
        configureNetwork(receiver, "udp", peer.localPort());
        receiver->findChild<QPushButton*>("tcpConnectButton")->click();
        QTRY_VERIFY(peer.hasPendingDatagrams());
        QCOMPARE(peer.receiveDatagram().data(), QByteArray("PERIOD?\n"));
        {
            MessageCloser closer;
            choose(version, version->findData("standard"));
            QCOMPARE(closer.count, 1);
            QVERIFY(closer.message.contains("Receiver_UDP"));
            QCOMPARE(version->currentData().toString(), QString("fixture-line"));
            QCOMPARE(ProtocolSettings::load().protocol, QString("fixture-line"));
        }
        peer.writeDatagram("PERIOD 1234\n", QHostAddress::LocalHost, udp->localPort());
        QTRY_COMPARE(value(receiver, "le_report_query_period"), QString("1234"));
        receiver->findChild<QLineEdit*>("le_report_period")->setText("777");
        receiver->findChild<QPushButton*>("btn_report_set")->click();
        QTRY_VERIFY(peer.hasPendingDatagrams());
        QCOMPARE(peer.receiveDatagram().data(), QByteArray("SET 777\n"));
        udp->disconnect();
        QTRY_COMPARE(value(receiver, "le_report_query_period"), QString("--"));
        choose(version, version->findData("standard"));
        QCOMPARE(ProtocolSettings::load().protocol, QString("standard"));
        choose(version, 0);
        QVERIFY(manager.uiProtocolId().isEmpty());
        QVERIFY(ProtocolSettings::load().protocol.isEmpty());
    }
}


void NormalizedDisplayTest::mixedInterfaces() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    struct Restore { QString old = QDir::currentPath(); ~Restore() { QDir::setCurrent(old); } } restore;
    QVERIFY(QDir::setCurrent(dir.path()));
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QUdpSocket peer;
    QVERIFY(peer.bind(QHostAddress(QHostAddress::LocalHost), quint16(0)));
    auto& manager = CommunicationManager::instance();
    {
        MainWindow window;
        window.setAttribute(Qt::WA_DontShowOnScreen);
        window.show();
        auto* tabs = window.findChild<QTabWidget*>("mainTabWidget");
        auto* version = window.findChild<QComboBox*>("protocolVersion");
        choose(version, version->findData("standard"));
        QVERIFY(!tabs->widget(0)->findChild<CommunicationBar*>());
        for (int i = 1; i < tabs->count(); ++i) {
            auto* view = tabs->widget(i);
            auto* bar = view->findChild<CommunicationBar*>();
            QVERIFY(bar);
            QCOMPARE(bar->pageNumber(), quint8(i + 1));
            auto base = serialPages().value(i + 1);
            for (const auto* mode : {"useTcp", "useUdp", "useSerial"}) {
                auto* button = bar->findChild<QPushButton*>(mode);
                QVERIFY(button && button->isEnabled());
                button->click();
                QVERIFY(button->isChecked());
                const auto id = base + (mode == QString("useTcp") ? "_TCP" : mode == QString("useUdp") ? "_UDP" : "");
                QCOMPARE(manager.uiDevice(i + 1), id);
                QVERIFY(manager.getDevice(id));
                QCOMPARE(manager.getUiProtocol(id)->shell(), UiBusinessProtocol::Shell::Standard);
            }
        }

        auto* low = page(window, "tab_leoTrack");
        auto* power = page(window, "tab_8");
        auto* nav = page(window, "tab_7");
        tabs->setCurrentWidget(low);
        configureNetwork(low, "tcp", server.serverPort());
        auto* toggle = low->findChild<QPushButton*>("tcpConnectButton");
        toggle->click();
        QVERIFY(!low->findChild<QPushButton*>("useSerial")->isEnabled());
        QTRY_VERIFY(server.hasPendingConnections());
        QScopedPointer<QTcpSocket> link(server.nextPendingConnection());
        QTRY_VERIFY(link->bytesAvailable() > 0);
        QVERIFY(link->readAll().startsWith(char(0x7E)));
        auto* codec = manager.getUiProtocol("LEO_TCP");
        QVERIFY(codec);
        QFile file(QFINDTESTDATA("leo-serial-7e.txt"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto frame = QByteArray::fromHex(file.readLine());
        link->write(frame.left(17));
        link->flush();
        QTest::qWait(20);
        QCOMPARE(value(low, "editProcessAzimuth"), QString("--"));

        configureNetwork(power, "udp", peer.localPort());
        auto* powerToggle = power->findChild<QPushButton*>("tcpConnectButton");
        powerToggle->click();
        auto* udp = qobject_cast<Udp*>(manager.getDevice("Power_UDP"));
        QVERIFY(udp && udp->isConnected());
        QTRY_VERIFY(peer.hasPendingDatagrams());
        const auto query = peer.receiveDatagram();
        QCOMPARE(query.senderPort(), int(udp->localPort()));
        QVERIFY(query.data().startsWith(char(0x7E)));
        QVERIFY(power->findChild<QLabel*>("connectionDetails")->text().contains(QString::number(udp->localPort())));
        QVERIFY(!power->findChild<QPushButton*>("useTcp")->isEnabled());
        QCOMPARE(manager.getUiProtocol("LEO_TCP"), codec);
        QCOMPARE(manager.uiDevice(4), QString("Navi"));
        QVERIFY(nav->findChild<QPushButton*>("useSerial")->isChecked());
        link->write(frame.mid(17));
        link->flush();
        QTRY_COMPARE(value(low, "editProcessAzimuth"), QString("359.000"));
        QTRY_VERIFY(link->bytesAvailable() > 0);
        QVERIFY(link->readAll().startsWith(char(0x7E)));
        QVERIFY(!peer.hasPendingDatagrams());
        auto savePage = [tabs, &window](QWidget* view, const QString& name) {
            const auto output = qEnvironmentVariable("UI_REVIEW_DIR");
            if (output.isEmpty()) return;
            tabs->setCurrentWidget(view);
            QCoreApplication::processEvents();
            QVERIFY(window.grab().save(output + "/" + name + ".png"));
        };
        savePage(low, "tcp-leo");
        savePage(power, "udp-power");
        powerToggle->click();
        QVERIFY(!udp->isConnected());
        QCOMPARE(value(low, "editProcessAzimuth"), QString("359.000"));
        toggle->click();
        QTRY_VERIFY(!manager.getDevice("LEO_TCP")->isConnected());
        QTRY_COMPARE(value(low, "editProcessAzimuth"), QString("--"));
        low->findChild<QPushButton*>("useUdp")->click();
        configureNetwork(low, "udp", peer.localPort());
        low->findChild<QPushButton*>("useTcp")->click();
        QVERIFY(low->findChild<QLabel*>("connectionDetails")->text().contains(QString::number(server.serverPort())));
    }
    {
        MainWindow restored;
        QCOMPARE(manager.uiDevice(2), QString("LEO_TCP"));
        QCOMPARE(manager.uiDevice(5), QString("Power_UDP"));
        QCOMPARE(manager.uiDevice(4), QString("Navi"));
        QVERIFY(!manager.getDevice("LEO_TCP")->isConnected());
        auto* power = page(restored, "tab_8");
        QVERIFY(power->findChild<QPushButton*>("useUdp")->isChecked());
        QVERIFY(power->findChild<QLabel*>("connectionDetails")->text().contains(QString::number(peer.localPort())));
        auto* low = page(restored, "tab_leoTrack");
        QVERIFY(low->findChild<QLabel*>("connectionDetails")->text().contains(QString::number(server.serverPort())));
        QTimer::singleShot(0, low, [low] {
            auto* dialog = low->findChild<TcpConfigDialog*>();
            dialog->findChild<QLineEdit*>("lineEditIP")->setText("example.invalid");
            dialog->reject();
        });
        low->findChild<QPushButton*>("tcpConfigButton")->click();
        QVERIFY(low->findChild<QLabel*>("connectionDetails")->text().contains("127.0.0.1"));
    }
}

void NormalizedDisplayTest::independentSerialPages() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    struct Restore { QString old = QDir::currentPath(); ~Restore() { QDir::setCurrent(old); } } restore;
    QVERIFY(QDir::setCurrent(temp.path()));
    auto& manager = CommunicationManager::instance();
    MainWindow window;
    auto* version = window.findChild<QComboBox*>("protocolVersion");
    auto* low = page(window,"tab_leoTrack");
    auto* power = page(window,"tab_8");
    CapturePort a("LEO_PORT"), b("POWER_PORT");
    manager.addDevice("LEO", &a);
    manager.addDevice("Power", &b);
    low->findChild<SerialControls*>()->setDevice(&a);
    power->findChild<SerialControls*>()->setDevice(&b);
    choose(version, version->findData("standard"));
    a.portConnect({});
    b.portConnect({});
    auto* tabs = window.findChild<QTabWidget*>("mainTabWidget");
    tabs->setCurrentWidget(low);
    QVERIFY(!a.bytes.isEmpty());
    QVERIFY(b.bytes.isEmpty());
    a.bytes.clear();
    tabs->setCurrentIndex(0);
    QVERIFY(a.bytes.isEmpty() && b.bytes.isEmpty());
    power->findChild<QPushButton*>("allOpenButton")->click();
    QVERIFY(!b.bytes.isEmpty());
    QVERIFY(a.bytes.isEmpty());
    b.bytes.clear();
    QFile file(QFINDTESTDATA("leo-serial-7e.txt"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    const auto frame = QByteArray::fromHex(file.readLine());
    b.dataReceived(b.instanceId(), frame);
    QCoreApplication::processEvents();
    QVERIFY(b.bytes.isEmpty());
    QCOMPARE(value(low, "editProcessAzimuth"), QString("--"));
    a.dataReceived(a.instanceId(), frame.left(19));
    b.disconnect();
    QVERIFY(a.isConnected());
    a.dataReceived(a.instanceId(), frame.mid(19));
    QTRY_COMPARE(value(low, "editProcessAzimuth"), QString("359.000"));
    QVERIFY(!a.bytes.isEmpty());
    QVERIFY(b.bytes.isEmpty());
    b.portConnect({});
    QByteArray record(58, 0);
    record[0] = char(0x3f);
    record[1] = char(0xff);
    record.replace(2, 4, QByteArray::fromHex("41480000"));
    b.dataReceived(b.instanceId(), UiBusinessProtocol::frame(UiBusinessProtocol::Shell::Standard,
                   0x84, QByteArray::fromHex("123405a03a") + record, false));
    QTRY_COMPARE(value(power, "antennaModuleVoltage"), QString("12.50"));
    a.disconnect();
    QTRY_COMPARE(value(low, "editProcessAzimuth"), QString("--"));
    QCOMPARE(value(power, "antennaModuleVoltage"), QString("12.50"));
    QVERIFY(b.isConnected());
    MessageCloser closer;
    choose(version, version->findData("custom"));
    QCOMPARE(closer.count, 1);
    QCOMPARE(manager.uiProtocolId(), QString("standard"));
    QVERIFY(closer.message.contains("Power"));
    b.disconnect();
    choose(version, version->findData("custom"));
    QCOMPARE(manager.uiProtocolId(), QString("custom"));
    QCOMPARE(manager.getUiProtocol("LEO")->shell(), UiBusinessProtocol::Shell::Custom);
    QCOMPARE(manager.getUiProtocol("Power")->shell(), UiBusinessProtocol::Shell::Custom);
}

void NormalizedDisplayTest::protocolCompatibility() {
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    struct Restore { QString old = QDir::currentPath(); ~Restore() { QDir::setCurrent(old); } } restore;
    QVERIFY(QDir::setCurrent(temp.path()));
    auto& manager = CommunicationManager::instance();
    QSettings config("config.ini", QSettings::IniFormat);
    config.setValue("UiProtocol/DeviceId", "LEO");
    config.setValue("UiProtocol/Shell", "custom");
    config.setValue("TerminalModem/DeviceId", "LEO");
    config.sync();
    {
        MainWindow window;
        QCOMPARE(manager.uiProtocolId(), QString("custom"));
        QCOMPARE(manager.uiDevice(5), QString("Power"));
        QVERIFY(!manager.getStandardProtocol("LEO"));
        QVERIFY(!config.contains("UiProtocol/Protocol"));
        choose(window.findChild<QComboBox*>("protocolVersion"), 0);
        QVERIFY(manager.uiProtocolId().isEmpty());
        QVERIFY(manager.getStandardProtocol("LEO"));
    }
    config.setValue("UiProtocol/Protocol", "missing-vendor");
    config.sync();
    {
        MainWindow window;
        QVERIFY(manager.uiProtocolId().isEmpty());
        QVERIFY(manager.getStandardProtocol("LEO"));
        QVERIFY(window.findChild<QComboBox*>("protocolVersion")->currentText().contains(QStringLiteral("配置无效")));
    }
}

void NormalizedDisplayTest::businessRemoteSources() {
    QTemporaryDir directory;QVERIFY(directory.isValid());struct Restore{QString old=QDir::currentPath();~Restore(){QDir::setCurrent(old);}}restore;QVERIFY(QDir::setCurrent(directory.path()));
    for(bool remote:{false,true}){
        {QSettings config("config.ini",QSettings::IniFormat);config.setValue("UiProtocol/DeviceId","VF_UDP");config.setValue("UiProtocol/RemoteLeo",remote);config.setValue("UiProtocol/RemoteHighOrbitCalculated",remote);config.sync();}
        MainWindow window;auto* source=CommunicationManager::instance().getDevice("LEO");
        QByteArray leo(146,0);leo[0]=char(0xFF);leo[1]=char(0xFF);QByteArray calculated=QByteArray::fromHex("0f3fa00000402000004070000040800000");
        source->dataReceived(source->instanceId(),UiBusinessProtocol::frame(UiBusinessProtocol::Shell::Standard,0x84,QByteArray::fromHex("000102a092")+leo,false));
        source=CommunicationManager::instance().getDevice("HighOrbit");
        source->dataReceived(source->instanceId(),UiBusinessProtocol::frame(UiBusinessProtocol::Shell::Standard,0x84,QByteArray::fromHex("000208a411")+calculated,false));
        auto* high=page(window,"tabHighOrbitStarTracking");auto* low=page(window,"tab_leoTrack");
        // Obsolete INI source switches no longer suppress data from either page.
        QTRY_COMPARE(value(high,"leTheoryAzimuth"),QString("1.250"));
        QTRY_COMPARE(value(low,"editCountdown"),QString("0"));
        QVERIFY(low->findChild<QPushButton*>("btnRealtime")->isEnabled());
    }
}

void NormalizedDisplayTest::homeSummary() {
    MainWindow window;
    auto* home = page(window, "tab_1");
    auto* receiver = window.receiver();
    auto lamp = [home](const char* id) { return home->findChild<QLabel*>(id)->text(); };
    DisplaySnapshot nav;
    nav.navigation.emplace().longitude_deg = 120.125;
    nav.navigation->satellite_count = 0;
    receiver->submitDecodedSnapshot(nav);
    QTRY_COMPARE(value(home, "longitudeEdit"), QString("120.1250000"));
    QCOMPARE(value(home, "satelliteCountEdit"), QString("0"));
    DisplaySnapshot high;
    auto& h = high.high_orbit.emplace();
    h.if_channels[4].down_frequency_hz = 9007199254740993ULL;
    h.if_channels[4].state = 1;
    h.rx_beams[0].power_state = 1;
    h.tx_beams[5].power_state = 2;
    h.rx_beams[1].receiver_state = 0;
    receiver->submitDecodedSnapshot(high);
    QTRY_COMPARE(value(home, "homeIf5_2"), QString("9007199254740993"));
    QCOMPARE(lamp("powerStatus"), QStringLiteral("异常"));
    QCOMPARE(lamp("receiverStatus"), QStringLiteral("未运行"));
    QCOMPARE(lamp("intermediateFreqStatus"), QStringLiteral("正常"));
    QVERIFY(home->findChild<QLineEdit*>("homeIf5_2")->isReadOnly());
    DisplaySnapshot wave;
    wave.wave.emplace().tx_state[1][2] = 1;
    wave.home.emplace().navigation.longitude_deg = 88; // ignored, never override the navigation page
    wave.home->device_state.fill(1);
    wave.leo.emplace().stage_pointing[1].azimuth_deg = 32.5f;
    receiver->submitDecodedSnapshot(wave);
    QTRY_COMPARE(lamp("antennaArrayStatus"), QStringLiteral("正常"));
    QVERIFY(lamp("summaryLeo").contains("32.500"));
    QCOMPARE(lamp("wholeMachineStatus"), QString("--"));
    QCOMPARE(value(home, "longitudeEdit"), QString("120.1250000"));
    high.high_orbit.emplace();
    receiver->submitDecodedSnapshot(high);
    QTRY_COMPARE(value(home, "homeIf5_2"), QString("--"));
    QCOMPARE(lamp("powerStatus"), QString("--"));
    QCOMPARE(value(home, "longitudeEdit"), QString("120.1250000"));
    QCOMPARE(lamp("antennaArrayStatus"), QStringLiteral("正常"));
    nav.navigation.emplace();
    receiver->submitDecodedSnapshot(nav);
    QTRY_COMPARE(value(home, "longitudeEdit"), QString("--"));
}
void NormalizedDisplayTest::businessReplyMessages() {
    QTemporaryDir directory;QVERIFY(directory.isValid());struct Restore{QString old=QDir::currentPath();~Restore(){QDir::setCurrent(old);}}restore;QVERIFY(QDir::setCurrent(directory.path()));
    {QSettings config("config.ini",QSettings::IniFormat);config.setValue("UiProtocol/DeviceId","VF_UDP");config.sync();}
    MainWindow window;auto& manager=CommunicationManager::instance();
    page(window, "tabHighOrbitStarTracking")->findChild<QPushButton*>("useUdp")->click();
    auto* udp = qobject_cast<Udp*>(manager.getDevice("HighOrbit_UDP"));
    QUdpSocket peer;QVERIFY(peer.bind(QHostAddress(QHostAddress::LocalHost),quint16(0)));udp->portConnect({"127.0.0.1",0,"127.0.0.1",peer.localPort()});QTRY_VERIFY(peer.hasPendingDatagrams());peer.receiveDatagram();
    MessageCloser closer;
    for(int result:{0x23,0x24,0x20,0x21}) {
        if(result!=0x20)QVERIFY(manager.sendUiOperation(8,3,{{"channel",1},{"up_frequency_hz",0},{"down_frequency_hz",0}})>0);
        const auto seq=manager.getUiProtocol("HighOrbit_UDP")->lastSequence();QByteArray body(6,0);body[0]=char(seq>>8);body[1]=char(seq);body[2]=8;body[3]=3;body[4]=1;body[5]=char(result);
        QSignalSpy replies(&manager,&CommunicationManager::uiOperationResult);
        peer.writeDatagram(UiBusinessProtocol::frame(UiBusinessProtocol::Shell::Standard,0x81,body,false),QHostAddress::LocalHost,udp->localPort());QTRY_COMPARE(replies.size(),1);
        QCOMPARE(closer.count,result==0x21?1:0);QCOMPARE(value(page(window,"tabHighOrbitStarTracking"),"leChannel1UpFreq"),QString("--"));
    }
    QVERIFY(closer.message.contains("RESULT=0x21"));
}
QTEST_MAIN(NormalizedDisplayTest)
#include "tst_normalized_display.moc"
