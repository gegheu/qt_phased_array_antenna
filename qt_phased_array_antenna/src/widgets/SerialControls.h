#pragma once

#include "icommunication.h"
#include <QPointer>
#include <QSerialPort>

class QPushButton;
class QWidget;

// One binding per page. Only committed settings survive closing the dialog.
class SerialControls final : public QObject
{
    Q_OBJECT
public:
    SerialControls(QWidget* page, QPushButton* configure, QPushButton* toggle);
    void setDevice(ICommunication* device);
    bool isConnected() const { return m_device && m_device->isConnected(); }

signals:
    void statusChanged();
    void received(const QByteArray& bytes);

private:
    void configure();
    void toggle();
    void updateButtons(bool connected);

    QWidget* m_page;
    QPushButton* m_configure;
    QPushButton* m_toggle;
    QPointer<ICommunication> m_device;
    QString m_port;
    int m_baud = 115200;
    QSerialPort::DataBits m_dataBits = QSerialPort::Data8;
    QSerialPort::Parity m_parity = QSerialPort::NoParity;
    QSerialPort::StopBits m_stopBits = QSerialPort::OneStop;
};
