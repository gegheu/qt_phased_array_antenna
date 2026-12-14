#pragma once

#include <QDialog>
#include <QSerialPort>

namespace Ui { class SerialConfigDialog; }

class SerialConfigDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SerialConfigDialog(QWidget* parent = nullptr);
    ~SerialConfigDialog() override;

    QString portName() const;
    int baudRate() const;
    QSerialPort::DataBits dataBits() const;
    QSerialPort::Parity parity() const;
    QSerialPort::StopBits stopBits() const;
    bool hexDisplay() const;
    void setCurrentConfig(const QString& port, int baud, QSerialPort::DataBits dataBits,
        QSerialPort::Parity parity, QSerialPort::StopBits stopBits, bool hexDisplay);
    void accept() override;

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void onPortsChanged(const QStringList& ports);
    Ui::SerialConfigDialog* ui;
    QString m_selectedPort;
};
