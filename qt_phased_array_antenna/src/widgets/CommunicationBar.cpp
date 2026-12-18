#include "CommunicationBar.h"
#include "Tcp.h"
#include "TcpConfigDialog.h"
#include "Udp.h"
#include "UiRoutes.h"
#include <QButtonGroup>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

CommunicationBar::CommunicationBar(QWidget* page, quint8 number)
    : QWidget(page), m_page(number), m_base(serialPages().value(number)), m_modes(new QButtonGroup(this))
{
    setObjectName("communicationBar");
    setAttribute(Qt::WA_StyledBackground);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(8);
    row->addWidget(new QLabel(QStringLiteral("通信接口"), this));
    auto* modes = new QHBoxLayout;
    modes->setSpacing(0);
    row->addLayout(modes);
    const auto addMode = [this, modes](const char* name, const QString& title, const QString& id) {
        auto* button = new QPushButton(title, this);
        button->setObjectName(name);
        button->setCheckable(true);
        button->setProperty("portId", id);
        m_modes->addButton(button);
        modes->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, id] {
            if (id != m_id) emit portRequested(id);
        });
    };
    addMode("useSerial", QStringLiteral("串口"), m_base);
    addMode("useTcp", QStringLiteral("以太网 TCP"), m_base + "_TCP");
    addMode("useUdp", QStringLiteral("以太网 UDP"), m_base + "_UDP");
    row->addSpacing(4);
    const auto action = [this, row](const char* name, const QString& text) {
        auto* button = new QPushButton(text, this);
        button->setObjectName(name);
        row->addWidget(button);
        return button;
    };
    m_serialConfig = action("serialConfigButton", QStringLiteral("串口设置"));
    m_serialToggle = action("serialSwitch", QStringLiteral("打开串口"));
    m_netConfig = action("tcpConfigButton", QStringLiteral("网口设置"));
    m_netToggle = action("tcpConnectButton", QStringLiteral("断开连接"));
    m_netToggle->setMinimumWidth(m_netToggle->sizeHint().width());
    m_serial = new SerialControls(this, m_serialConfig, m_serialToggle);
    m_state = new QLabel(this);
    m_state->setObjectName("connectionState");
    m_details = new QLabel(this);
    m_details->setObjectName("connectionDetails");
    m_details->setTextFormat(Qt::PlainText);
    m_details->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    row->addSpacing(6);
    row->addWidget(m_state);
    row->addWidget(m_details, 1);
    connect(m_serial, &SerialControls::statusChanged, this, &CommunicationBar::refresh);
    connect(m_serial, &SerialControls::received, this, [this](const QByteArray& data) {
        if (isSerial()) emit received(data);
    });
    connect(m_netConfig, &QPushButton::clicked, this, &CommunicationBar::configureNetwork);
    connect(m_netToggle, &QPushButton::clicked, this, &CommunicationBar::toggleNetwork);
    setPort(m_base);
    auto* layout = qobject_cast<QVBoxLayout*>(page->layout());
    layout->setContentsMargins(8, 8, 8, layout->contentsMargins().bottom());
    layout->insertWidget(0, this);
}

void CommunicationBar::setDevices(ICommunication* serial, Tcp* tcp, Udp* udp)
{
    m_serial->setDevice(serial);
    if (m_tcp) QObject::disconnect(m_tcp, nullptr, this, nullptr);
    if (m_udp) QObject::disconnect(m_udp, nullptr, this, nullptr);
    m_tcp = tcp;
    m_udp = udp;
    for (ICommunication* device : {static_cast<ICommunication*>(tcp), static_cast<ICommunication*>(udp)}) {
        if (!device) continue;
        connect(device, &ICommunication::connectStatus, this,
                [this, device](const QString&, bool, const QString& error) {
                    if (device != network()) return;
                    refresh();
                    if (!error.isEmpty()) {
                        m_state->setText(QStringLiteral("网口错误"));
                        m_details->setText(error);
                        m_details->setToolTip(error);
                    }
                });
        connect(device, &ICommunication::dataReceived, this,
                [this, device](const QString&, const QByteArray& bytes) {
                    if (device == network()) emit received(bytes);
                });
    }
    refresh();
}

ICommunication* CommunicationBar::network() const
{
    if (isSerial()) return nullptr;
    if (isUdp()) return m_udp;
    return m_tcp;
}

bool CommunicationBar::isConnected() const
{
    return isSerial() ? m_serial->isConnected() : network() && network()->isConnected();
}

void CommunicationBar::setPort(const QString& id)
{
    for (auto* button : m_modes->buttons())
        if (button->property("portId").toString() == id) button->setChecked(true);
    if (m_id == id) return;
    m_id = id;
    if (!isSerial()) {
        QSettings ini(QStringLiteral("config.ini"), QSettings::IniFormat);
        ini.beginGroup("Network_" + id);
        m_config.host = ini.value("Host").toString();
        m_config.port = ini.value("Port").toInt();
        m_config.local = ini.value("LocalAddress", "0.0.0.0").toString();
        m_config.localPort = ini.value("LocalPort", 0).toInt();
        m_config.hex = ini.value("Hex", true).toBool();
        m_config.configured = ini.contains("Host") && ini.contains("Port");
    }
    refresh();
}

void CommunicationBar::configureNetwork()
{
    TcpConfigDialog dialog(this, m_page == 3);
    dialog.setCurrentConfig(m_config.host, m_config.port, m_config.hex, isUdp() ? "udp" : "tcp",
                            m_config.local, m_config.localPort);
    if (dialog.exec() != QDialog::Accepted) return;
    m_config = {dialog.ipAddress(), dialog.port(), dialog.localAddress(), dialog.localPort(), dialog.hexDisplay(), true};
    refresh();
    QSettings ini(QStringLiteral("config.ini"), QSettings::IniFormat);
    ini.beginGroup("Network_" + m_id);
    ini.setValue("Host", m_config.host);
    ini.setValue("Port", m_config.port);
    if (m_page == 3) ini.setValue("Hex", m_config.hex);
    if (isUdp()) {
        ini.setValue("LocalAddress", m_config.local);
        ini.setValue("LocalPort", m_config.localPort);
    }
    ini.sync();
    if (ini.status() != QSettings::NoError)
        QMessageBox::warning(this, QStringLiteral("保存失败"), QStringLiteral("本次配置已生效，无法写入 config.ini。"));
}

void CommunicationBar::toggleNetwork()
{
    auto* device = network();
    if (!device) return;
    if (device->isConnecting()) m_tcp->abortConnection();
    else if (device->isConnected()) device->disconnect();
    else {
        if (!m_config.configured) configureNetwork();
        if (!m_config.configured) return;
        if (isUdp()) device->portConnect({m_config.local, m_config.localPort, m_config.host, m_config.port});
        else device->portConnect({m_config.host, m_config.port});
        if (device->isConnecting()) refresh();
    }
}

void CommunicationBar::refresh()
{
    const bool open = isConnected();
    const bool pending = network() && network()->isConnecting();
    for (auto* button : m_modes->buttons())
        button->setEnabled(button->isChecked() || (!open && !pending));
    m_serialConfig->setVisible(isSerial());
    m_serialToggle->setVisible(isSerial());
    m_netConfig->setVisible(!isSerial());
    m_netToggle->setVisible(!isSerial());
    m_netConfig->setEnabled(!open && !pending);
    m_netToggle->setText(pending ? QStringLiteral("取消连接") :
                         isUdp() ? (open ? QStringLiteral("关闭网口") : QStringLiteral("打开网口")) :
                                   (open ? QStringLiteral("断开连接") : QStringLiteral("连接")));
    QString details = m_serialConfig->toolTip();
    if (!isSerial()) {
        details = QStringLiteral("尚未设置网口");
        if (m_config.configured) {
            details = m_config.host.isEmpty() ? QStringLiteral("仅接收")
                : QStringLiteral("目标 %1:%2").arg(m_config.host).arg(m_config.port);
            if (isUdp()) {
                const auto port = open ? m_udp->localPort() : m_config.localPort;
                details += QStringLiteral("    本地 %1:%2").arg(m_config.local, port ? QString::number(port) : QStringLiteral("自动"));
            }
        }
    }
    m_details->setText(details);
    m_details->setToolTip(details);
    QString status;
    if (pending) status = QStringLiteral("连接中");
    else if (isSerial()) status = open ? QStringLiteral("已打开") : QStringLiteral("未打开");
    else if (isUdp()) status = open ? QStringLiteral("已绑定") : QStringLiteral("未绑定");
    else status = open ? QStringLiteral("已连接") : QStringLiteral("未连接");
    m_state->setText(status);
    m_state->setStyleSheet(open ? QStringLiteral("color: #11774e; font-weight: bold;")
                                : QStringLiteral("color: #586c80;"));
}
