#include "mainwindow.h"
#include "ui_mainwindow.h"

#include "CommManager.h"
#include "SerialPort.h"
#include "CommunicationBar.h"
#include <QComboBox>
#include "ProtocolFactory.h"
#include "Tcp.h"
#include "Udp.h"
#include <QSettings>
#include <QFile>
#include <QScreen>
#include <QDebug>
#include "StatusDisplay.h"
#include <QTextEdit>
#include <QMessageBox>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent), ui(new Ui::MainWindow) {
    QFile theme(QStringLiteral(":/styles/monitor.qss"));
    if (theme.open(QFile::ReadOnly)) setStyleSheet(QString::fromUtf8(theme.readAll()));
    ui->setupUi(this);
    for (auto* tabs : findChildren<QTabWidget*>()) {
        tabs->setElideMode(Qt::ElideNone);
        tabs->setUsesScrollButtons(true);
    }
    if (auto* display = screen()) {
        const auto available = display->availableGeometry().size() - QSize(24, 56);
        resize(size().boundedTo(available));
    }
    // Stable PAGE order, independent of tab positions in the designer.
    m_pages = {ui->tab_1, ui->tab_leoTrack, ui->tab_6, ui->tab_7, ui->tab_8, ui->tab_9,
               ui->tabWaveControl, ui->tabHighOrbitStarTracking, ui->tabSatelliteSignalReceiver};
    initCommunicationSystem();
    initNormalizedDisplay();
    initUiBusinessProtocol();
}

void MainWindow::initCommunicationSystem() {
    auto& mgr = CommunicationManager::instance();
    m_bars = findChildren<CommunicationBar*>();
    for (auto* bar : m_bars) {
        const auto base = serialPages().value(bar->pageNumber());
        auto* serial = new SerialPort(base.toUpper() + "_PORT", this);
        auto* tcp = new Tcp(base.toUpper() + "_TCP_PORT", this);
        auto* udp = new Udp(base.toUpper() + "_UDP_PORT", this);
        mgr.addDevice(base, serial, CommunicationManager::Reception::ExplicitOnly);
        mgr.addDevice(base + "_TCP", tcp, CommunicationManager::Reception::ExplicitOnly);
        mgr.addDevice(base + "_UDP", udp, CommunicationManager::Reception::ExplicitOnly);
        bar->setDevices(serial, tcp, udp);
    }

    // Explicit, optional protocol binding. No connection is opened on startup.
    // Existing serial device IDs are reused; TCP uses a distinct configured ID.
    QSettings protocolConfig(QStringLiteral("config.ini"), QSettings::IniFormat);
    protocolConfig.beginGroup(QStringLiteral("TerminalModem"));
    const QString terminalId = protocolConfig.value(QStringLiteral("DeviceId")).toString();
    const QString transport =
        protocolConfig.value(QStringLiteral("Transport"), QStringLiteral("serial")).toString();
    if (!terminalId.isEmpty()) {
        if (transport == QStringLiteral("tcp") && !mgr.getDevice(terminalId))
            mgr.addDevice(terminalId, new Tcp(terminalId + QStringLiteral("_TCP"), this),
                          CommunicationManager::Reception::ExplicitOnly);
        if (transport == QStringLiteral("udp") && !mgr.getDevice(terminalId))
            mgr.addDevice(terminalId, new Udp(terminalId + QStringLiteral("_UDP"), this),
                          CommunicationManager::Reception::ExplicitOnly);
        const QString mode = protocolConfig.value(QStringLiteral("Mode"), QStringLiteral("standard")).toString();
        if ((transport != QStringLiteral("serial") && transport != QStringLiteral("tcp") &&
             transport != QStringLiteral("udp")) ||
            (transport == QStringLiteral("serial") && !qobject_cast<SerialPort*>(mgr.getDevice(terminalId))) ||
            (transport == QStringLiteral("tcp") && !qobject_cast<Tcp*>(mgr.getDevice(terminalId))) ||
            (transport == QStringLiteral("udp") && !qobject_cast<Udp*>(mgr.getDevice(terminalId))) ||
            mode != QStringLiteral("standard") ||
            !mgr.selectProtocol(terminalId, CommunicationManager::ProtocolMode::Standard))
            qWarning() << "TerminalModem binding was not activated; check DeviceId/Transport/Mode";
        else
            m_terminalDevice = terminalId;
    }
}

void MainWindow::initNormalizedDisplay() {
    connect(ui->tab_leoTrack, &LEOTrackPage::pointingChanged, this,
            [this](const DeviceData::StagePointing& pointing) { StatusDisplay::homeLeo(ui->tab_1, pointing); });
    DeviceData::DisplaySnapshot empty;
    empty.leo.emplace();
    empty.navigation.emplace();
    empty.power.emplace();
    empty.antenna.emplace();
    empty.wave.emplace();
    empty.high_orbit.emplace();
    empty.high_orbit_calculated.emplace();
    empty.signal_receiver.emplace();
    applySnapshot(empty);
    m_receiver = new ReceivePlaceholder(this);
    // Receiver output is delivered in its GUI owner thread; the context disconnects
    // automatically on window destruction. No extra queued GUI update survives stop().
    connect(m_receiver, &ReceivePlaceholder::snapshotReady, this, &MainWindow::applySnapshot);
    m_receiver->start();
}

void MainWindow::applySnapshot(const DeviceData::DisplaySnapshot& snapshot) {
    if (snapshot.power) StatusDisplay::power(ui->tab_8, *snapshot.power);
    if (snapshot.navigation) StatusDisplay::navigation(ui->tab_7, *snapshot.navigation);
    if (snapshot.antenna) StatusDisplay::antenna(ui->tab_9, *snapshot.antenna);
    if (snapshot.wave) StatusDisplay::wave(ui->tabWaveControl, *snapshot.wave);
    if (snapshot.high_orbit) StatusDisplay::highOrbit(ui->tabHighOrbitStarTracking, *snapshot.high_orbit);
    if (snapshot.high_orbit_calculated)
        StatusDisplay::highOrbitCalculated(ui->tabHighOrbitStarTracking, *snapshot.high_orbit_calculated);
    if (snapshot.signal_receiver)
        StatusDisplay::signalReceiver(ui->tabSatelliteSignalReceiver, *snapshot.signal_receiver);
    StatusDisplay::home(ui->tab_1, snapshot);
    if (snapshot.leo) ui->tab_leoTrack->applySnapshot(*snapshot.leo);
}

MainWindow::~MainWindow() {
    m_receiver->stop();
    delete ui;
}

void MainWindow::updateProtocolControls() {
    m_version->setCurrentIndex(m_version->findData(m_settings.protocol));
    for (auto* bar : m_bars) bar->setPort(m_settings.ports.value(bar->pageNumber()));
}

void MainWindow::changeSettings(const ProtocolSettings& next) {
    QString error;
    const bool success = activateProtocol(next, &error);
    updateProtocolControls();
    if (!success) {
        QMessageBox::warning(this, QStringLiteral("切换失败"), error);
        return;
    }
    if (!next.save())
        QMessageBox::warning(this, QStringLiteral("保存失败"), QStringLiteral("设置已生效，但无法写入 config.ini。"));
}

bool MainWindow::activateProtocol(const ProtocolSettings& settings, QString* error) {
    auto& manager = CommunicationManager::instance();
    const bool hadTerminal = !m_terminalDevice.isEmpty() && manager.businessProtocol(m_terminalDevice);
    if (!manager.configureUiProtocol(settings.protocol, settings.ports, error)) return false;
    m_version->setItemText(0, QStringLiteral("未启用（保留原有功能）"));
    m_version->setToolTip(QStringLiteral("所有分系统统一使用此协议版本，切换前请关闭已打开的业务端口。"));
    if (hadTerminal && !manager.businessProtocol(m_terminalDevice))
        manager.selectProtocol(m_terminalDevice, CommunicationManager::ProtocolMode::Standard);

    m_settings = settings;
    return true;
}

void MainWindow::initUiBusinessProtocol() {
    auto& manager = CommunicationManager::instance();
    m_version = ui->tab_1->findChild<QComboBox*>("protocolVersion");
    m_version->addItem(QStringLiteral("未启用（保留原有功能）"), QString());
    for (const auto& entry : ProtocolFactory::protocols()) m_version->addItem(entry.label, entry.id);
    const auto initial = ProtocolSettings::load();
    QString error;
    if (!activateProtocol(initial, &error)) {
        m_version->setItemText(0, QStringLiteral("配置无效，请重新选择"));
        m_version->setToolTip(error);
        qWarning() << "UiProtocol configuration invalid" << error;
    }
    updateProtocolControls();
    connect(m_version, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        auto next = m_settings;
        next.protocol = m_version->itemData(index).toString();
        changeSettings(next);
    });
    for (auto* bar : m_bars) {
        connect(bar, &CommunicationBar::portRequested, this, [this, bar](const QString& id) {
            auto next = m_settings;
            next.ports[bar->pageNumber()] = id;
            changeSettings(next);
        });
    }
    connect(&manager, &CommunicationManager::uiSnapshot, this,
            [this](const QString& source, DeviceData::DisplaySnapshot snapshot) {
                const auto& manager = CommunicationManager::instance();
                snapshot.home.reset();
                if (source != manager.uiDevice(2)) snapshot.leo.reset();
                if (source != manager.uiDevice(4)) snapshot.navigation.reset();
                if (source != manager.uiDevice(5)) snapshot.power.reset();
                if (source != manager.uiDevice(6)) snapshot.antenna.reset();
                if (source != manager.uiDevice(7)) snapshot.wave.reset();
                if (source != manager.uiDevice(8)) {
                    snapshot.high_orbit.reset();
                    snapshot.high_orbit_calculated.reset();
                }
                if (source != manager.uiDevice(9)) snapshot.signal_receiver.reset();
                m_receiver->submitDecodedSnapshot(snapshot);
            });
    connect(&manager, &CommunicationManager::uiOperationResult, this,
            [this](const QString& source, quint16 seq, quint8 page, quint8 key, quint8 result,
                       const QByteArray& readback) {
                if (source != CommunicationManager::instance().uiDevice(page)) return;
                const auto text = QStringLiteral("操作应答 SEQ=%1 PAGE=%2 KEY=%3 RESULT=%4 DATA=%5")
                                      .arg(seq)
                                      .arg(page, 2, 16, QChar('0'))
                                      .arg(key, 2, 16, QChar('0'))
                                      .arg(result, 2, 16, QChar('0'))
                                      .arg(QString::fromLatin1(readback.toHex(' ').toUpper()));
                QTextEdit* log = page == 6 ? ui->tab_9->findChild<QTextEdit*>(QStringLiteral("ante_recv_log"))
                                 : page == 3
                                     ? ui->tab_6->findChild<QTextEdit*>(source == "VF" ? "serialLogDisplay" : "tcpLogDisplay")
                                     : nullptr;
                if (log) {
                    log->moveCursor(QTextCursor::End);
                    log->insertPlainText(text + '\n');
                } else
                    qDebug().noquote() << text;
                if (result == 0x21 || result == 0x22 || (result >= 0x25 && result <= 0x29))
                    QMessageBox::warning(this, QStringLiteral("设备返回错误"),
                                         QStringLiteral("PAGE=%1 KEY=%2 RESULT=0x%3")
                                             .arg(page, 2, 16, QChar('0'))
                                             .arg(key, 2, 16, QChar('0'))
                                             .arg(result, 2, 16, QChar('0')));
            });
    const auto query = [](int page) {
        auto& manager = CommunicationManager::instance();
        auto* device = manager.getDevice(manager.uiDevice(page));
        if (page <= 1 || !device || !device->isConnected()) return;
        if (auto* udp = qobject_cast<Udp*>(device); udp && !udp->hasPeer()) return;
        QString error;
        if (manager.sendUiQuery(quint8(page), {}, &error) < 0) qWarning() << "UI query send failed" << error;
    };
    connect(ui->mainTabWidget, &QTabWidget::currentChanged, this, [this, query](int index) {
        query(m_pages.indexOf(ui->mainTabWidget->widget(index)) + 1);
    });
    for (const auto& id : manager.deviceIds()) {
        connect(manager.getDevice(id), &ICommunication::connectStatus, this,
                [query, id](const QString&, bool connected, const QString&) {
                    if (!connected) return;
                    const auto page = pageForPort(id);
                    if (page && CommunicationManager::instance().uiDevice(page) == id) query(page);
                });
    }
}
