#include "SerialControls.h"
#include "SerialConfigDialog.h"
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>

SerialControls::SerialControls(QWidget* page, QPushButton* configure, QPushButton* toggle)
    : QObject(page), m_page(page), m_configure(configure), m_toggle(toggle)
{
    connect(configure, &QPushButton::clicked, this, &SerialControls::configure);
    connect(toggle, &QPushButton::clicked, this, &SerialControls::toggle);
}

void SerialControls::setDevice(ICommunication* device)
{
    if (m_device) QObject::disconnect(m_device, nullptr, this, nullptr);
    m_device = device;
    if (!device) {
        updateButtons(false);
        return;
    }
    QSettings config(QStringLiteral("config.ini"), QSettings::IniFormat);
    config.beginGroup("Serial_" + device->instanceId());
    m_port = config.value("Port").toString();
    m_baud = config.value("Baud", 115200).toInt();
    m_dataBits = QSerialPort::DataBits(config.value("DataBits", int(QSerialPort::Data8)).toInt());
    m_parity = QSerialPort::Parity(config.value("Parity", int(QSerialPort::NoParity)).toInt());
    m_stopBits = QSerialPort::StopBits(config.value("StopBits", int(QSerialPort::OneStop)).toInt());
    updateButtons(isConnected());

    connect(device, &ICommunication::connectStatus, this,
        [this](const QString&, bool connected, const QString& error) {
            updateButtons(connected);
            if (!connected && !error.isEmpty())
                QMessageBox::warning(m_page, QStringLiteral("打开失败"), error);
        });
    connect(device, &ICommunication::dataReceived, this,
        [this](const QString&, const QByteArray& data) { emit received(data); });
}

void SerialControls::configure()
{
    SerialConfigDialog dialog(m_page);
    dialog.setCurrentConfig(m_port, m_baud, m_dataBits, m_parity, m_stopBits, true);
    if (dialog.exec() != QDialog::Accepted) return;
    m_port = dialog.portName();
    m_baud = dialog.baudRate();
    m_dataBits = dialog.dataBits();
    m_parity = dialog.parity();
    m_stopBits = dialog.stopBits();
    updateButtons(isConnected());
    if (!m_device) return;
    QSettings config(QStringLiteral("config.ini"), QSettings::IniFormat);
    config.beginGroup("Serial_" + m_device->instanceId());
    config.setValue("Port", m_port);
    config.setValue("Baud", m_baud);
    config.setValue("DataBits", int(m_dataBits));
    config.setValue("Parity", int(m_parity));
    config.setValue("StopBits", int(m_stopBits));
    config.sync();
    if (config.status() != QSettings::NoError)
        QMessageBox::warning(m_page, QStringLiteral("保存失败"), QStringLiteral("本次配置已生效，无法写入 config.ini。"));
}

void SerialControls::toggle()
{
    if (!m_device) return;
    if (isConnected()) {
        m_device->disconnect();
    } else if (m_port.isEmpty()) {
        QMessageBox::warning(m_page, QStringLiteral("警告"), QStringLiteral("串口配置缺失"));
    } else {
        for (auto* other : m_page->window()->findChildren<SerialControls*>()) {
            if (other != this && other->isConnected() && m_port.compare(other->m_port, Qt::CaseInsensitive) == 0) {
                QMessageBox::warning(m_page, QStringLiteral("串口已占用"),
                                     QStringLiteral("其他页面已打开 %1，请为本页选择另一个串口。").arg(m_port));
                return;
            }
        }
        m_device->portConnect({m_port, m_baud, int(m_dataBits), int(m_parity), int(m_stopBits)});
    }
}

void SerialControls::updateButtons(bool connected)
{
    m_configure->setEnabled(!connected);
    const auto details = m_port.isEmpty() ? QStringLiteral("尚未选择串口")
                                          : QStringLiteral("%1 · %2 bps").arg(m_port).arg(m_baud);
    m_configure->setToolTip(details);
    m_toggle->setToolTip(details);
    m_toggle->setText(connected ? QStringLiteral("关闭串口") : QStringLiteral("打开串口"));
    emit statusChanged();
}
