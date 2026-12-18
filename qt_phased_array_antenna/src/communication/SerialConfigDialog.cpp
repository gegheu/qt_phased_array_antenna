#include "SerialConfigDialog.h"
#include "ui_SeialCongigDialog.h"
#include "SerialPortManager.h"
#include <QCollator>
#include <QMessageBox>
#include <QSettings>
#include <algorithm>

SerialConfigDialog::SerialConfigDialog(QWidget* parent)
    : QDialog(parent), ui(new Ui::SerialConfigDialog)
{
    ui->setupUi(this);
    const QStringList defaults = {"1200", "2400", "4800", "9600", "19200", "38400", "57600",
        "115200", "230400", "345600", "460800", "576000", "921600", "1382400"};
    QSettings settings("config.ini", QSettings::IniFormat);
    const auto rates = settings.value("BaudRates/myBaud").toStringList();
    ui->baudrate->addItems(rates.isEmpty() ? defaults : rates);
    ui->stopbits->addItem("1", int(QSerialPort::OneStop));
    ui->stopbits->addItem("1.5", int(QSerialPort::OneAndHalfStop));
    ui->stopbits->addItem("2", int(QSerialPort::TwoStop));
    ui->parity->addItem("None", int(QSerialPort::NoParity));
    ui->parity->addItem("Even", int(QSerialPort::EvenParity));
    ui->parity->addItem("Odd", int(QSerialPort::OddParity));
    ui->databits->addItems({"5", "6", "7", "8"});
    setCurrentConfig({}, 115200, QSerialPort::Data8, QSerialPort::NoParity, QSerialPort::OneStop, true);
}

SerialConfigDialog::~SerialConfigDialog()
{
    if (isVisible()) hide();
    delete ui;
}

void SerialConfigDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    auto& manager = SerialPortManager::instance();
    manager.startMonitoring();
    onPortsChanged(manager.availablePorts());
    connect(&manager, &SerialPortManager::portsChanged, this, &SerialConfigDialog::onPortsChanged);
}

void SerialConfigDialog::hideEvent(QHideEvent* event)
{
    auto& manager = SerialPortManager::instance();
    disconnect(&manager, &SerialPortManager::portsChanged, this, &SerialConfigDialog::onPortsChanged);
    manager.stopMonitoring();
    QDialog::hideEvent(event);
}

void SerialConfigDialog::onPortsChanged(const QStringList& ports)
{
    if (!portName().isEmpty()) m_selectedPort = portName();
    ui->serial_name->clear();
    for (const auto& display : ports)
        ui->serial_name->addItem(display, display.section(' ', 0, 0));
    if (!m_selectedPort.isEmpty())
        ui->serial_name->setCurrentIndex(ui->serial_name->findData(m_selectedPort));
}

QString SerialConfigDialog::portName() const { return ui->serial_name->currentData().toString(); }
int SerialConfigDialog::baudRate() const { return ui->baudrate->currentText().toInt(); }
bool SerialConfigDialog::hexDisplay() const { return ui->hex_Button->isChecked(); }

QSerialPort::DataBits SerialConfigDialog::dataBits() const
{
    return QSerialPort::DataBits(ui->databits->currentText().toInt());
}

QSerialPort::Parity SerialConfigDialog::parity() const
{
    return QSerialPort::Parity(ui->parity->currentData().toInt());
}

QSerialPort::StopBits SerialConfigDialog::stopBits() const
{
    return QSerialPort::StopBits(ui->stopbits->currentData().toInt());
}

void SerialConfigDialog::setCurrentConfig(const QString& port, int baud, QSerialPort::DataBits dataBits,
    QSerialPort::Parity parity, QSerialPort::StopBits stopBits, bool hexDisplay)
{
    m_selectedPort = port;
    ui->serial_name->setCurrentIndex(port.isEmpty() ? 0 : ui->serial_name->findData(port));
    ui->baudrate->setCurrentText(QString::number(baud));
    ui->databits->setCurrentText(QString::number(dataBits));
    ui->parity->setCurrentIndex(ui->parity->findData(int(parity)));
    ui->stopbits->setCurrentIndex(ui->stopbits->findData(int(stopBits)));
    (hexDisplay ? ui->hex_Button : ui->ascii_Button)->setChecked(true);
}

void SerialConfigDialog::accept()
{
    if (baudRate() <= 0) {
        QMessageBox::warning(this, QStringLiteral("串口设置"), QStringLiteral("波特率必须为正整数"));
        return;
    }
    QStringList rates;
    for (int i = 0; i < ui->baudrate->count(); ++i)
        rates << ui->baudrate->itemText(i);
    if (!rates.contains(ui->baudrate->currentText())) rates << ui->baudrate->currentText();
    QCollator collator;
    collator.setNumericMode(true);
    std::sort(rates.begin(), rates.end(), collator);
    QSettings settings("config.ini", QSettings::IniFormat);
    settings.setValue("BaudRates/myBaud", rates);
    QDialog::accept();
}
