#pragma once

#include <QObject>
#include <QTimer>
#include <QSerialPortInfo>
#include <QStringList>

class SerialPortManager : public QObject
{
    Q_OBJECT

public:
    static SerialPortManager& instance();

    QStringList availablePorts() const;
    void startMonitoring(int intervalMs = 1000);
    void stopMonitoring();

signals:
    void portsChanged(const QStringList& ports);

private:
    explicit SerialPortManager(QObject* parent = nullptr);

    void refreshPorts();

    QTimer* m_timer;
    QStringList m_currentPorts;
    int m_users = 0;
};
