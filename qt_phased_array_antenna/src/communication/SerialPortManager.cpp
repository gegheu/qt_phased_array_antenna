#include "SerialPortManager.h"
#include <QDebug>

SerialPortManager& SerialPortManager::instance()
{
    static SerialPortManager manager;
    return manager;
}

SerialPortManager::SerialPortManager(QObject* parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
{
    connect(m_timer, &QTimer::timeout, this, &SerialPortManager::refreshPorts);
}

QStringList SerialPortManager::availablePorts() const
{
    return m_currentPorts;
}

void SerialPortManager::startMonitoring(int intervalMs)
{
    if (++m_users == 1) {
        refreshPorts();
        m_timer->start(intervalMs);
    }
}

void SerialPortManager::stopMonitoring()
{
    if (m_users > 0 && --m_users == 0) m_timer->stop();
}

void SerialPortManager::refreshPorts()
{
    QStringList newPorts;

    try {
        for (const auto& port : QSerialPortInfo::availablePorts()) {
            newPorts << QString(port.portName() + " " + port.description());
        }
    }
    catch (...) {
        qWarning() << "Error while enumerating serial ports";
        return;
    }

    // 排序
    newPorts.sort();

    if (newPorts != m_currentPorts) {
        m_currentPorts = newPorts;
        emit portsChanged(m_currentPorts);
    }
}
