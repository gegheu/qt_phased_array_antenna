#pragma once
#include "icommunication.h"
#include <QHostAddress>
#include <QUdpSocket>

class Udp : public ICommunication {
    Q_OBJECT
public:
    explicit Udp(const QString& instanceId = "", QObject* parent = nullptr);
    ~Udp() override;
    // {local IP, local port, peer IP, peer port}. Local port 0 chooses a free port.
    // Empty peer IP + peer port 0 is receive-only; a configured peer is filtered.
    void portConnect(const QVariantList& params) override;
    bool isConnected() const override; // local socket bound, NOT peer reachability
    bool hasPeer() const { return m_peerPort != 0; }
    void readData() override;
    QHostAddress localAddress() const { return m_socket->localAddress(); }
    quint16 localPort() const { return m_socket->localPort(); }
protected:
    qint64 writeData(const QByteArray& data) override;
    QIODevice* getDevice() override { return m_socket; }
    void doDisconnect() override;
private:
    QUdpSocket* m_socket;
    QHostAddress m_peerAddress;
    quint16 m_peerPort = 0;
};
