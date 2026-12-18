#pragma once

#include "SerialControls.h"
#include <QWidget>

class QLabel;
class QButtonGroup;
class Tcp;
class Udp;

class CommunicationBar final : public QWidget {
    Q_OBJECT
public:
    CommunicationBar(QWidget* page, quint8 pageNumber);
    void setDevices(ICommunication* serial, Tcp* tcp = nullptr, Udp* udp = nullptr);
    void setPort(const QString& id);
    quint8 pageNumber() const { return m_page; }
    QString deviceId() const { return m_id; }
    bool isSerial() const { return m_id == m_base; }
    bool isConnected() const;
    bool hexDisplay() const { return m_config.hex; }

signals:
    void portRequested(const QString& id);
    void received(const QByteArray& data);

private:
    struct NetworkConfig {
        QString host;
        int port = 0;
        QString local = QStringLiteral("0.0.0.0");
        int localPort = 0;
        bool hex = true;
        bool configured = false;
    };
    void configureNetwork();
    void toggleNetwork();
    void refresh();
    bool isUdp() const { return m_id.endsWith("_UDP"); }
    ICommunication* network() const;

    const quint8 m_page;
    const QString m_base;
    QString m_id;
    SerialControls* m_serial;
    QPointer<Tcp> m_tcp;
    QPointer<Udp> m_udp;
    NetworkConfig m_config;
    QButtonGroup* m_modes;
    QPushButton *m_serialConfig, *m_serialToggle, *m_netConfig, *m_netToggle;
    QLabel *m_state, *m_details;
};
