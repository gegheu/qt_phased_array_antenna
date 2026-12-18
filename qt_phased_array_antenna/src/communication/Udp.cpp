#include "Udp.h"
#include <QNetworkDatagram>

Udp::Udp(const QString& instanceId, QObject* parent)
    : ICommunication(instanceId, parent), m_socket(new QUdpSocket(this)) {
    connect(m_socket, &QUdpSocket::readyRead, this, &Udp::readData);
}
Udp::~Udp() { if (isConnected()) doDisconnect(); }

void Udp::portConnect(const QVariantList& params) {
    if (isConnected()) return;
    bool localOk = false, peerOk = false;
    const int local = params.size() == 4 ? params.at(1).toInt(&localOk) : -1;
    const int peer = params.size() == 4 ? params.at(3).toInt(&peerOk) : -1;
    const QHostAddress localAddress(params.value(0).toString());
    const QHostAddress peerAddress(params.value(2).toString());
    const bool receiveOnly = params.value(2).toString().isEmpty() && peer == 0;
    if (params.size() != 4 || !localOk || !peerOk || local < 0 || local > 65535 ||
        peer < 0 || peer > 65535 || localAddress.isNull() ||
        (!receiveOnly && (peerAddress.isNull() || peer == 0))) {
        emit connectStatus(instanceId(), false, QStringLiteral("UDP地址或端口无效"));
        return;
    }
    if (!m_socket->bind(localAddress, quint16(local), QAbstractSocket::DontShareAddress)) {
        emit connectStatus(instanceId(), false, m_socket->errorString());
        return;
    }
    m_peerAddress = peerAddress;
    m_peerPort = quint16(peer);
    emit connectStatus(instanceId(), true, QString());
}
bool Udp::isConnected() const { return m_socket->state() == QAbstractSocket::BoundState; }
qint64 Udp::writeData(const QByteArray& data) {
    if (m_peerAddress.isNull() || !m_peerPort) return -1;
    return m_socket->writeDatagram(data, m_peerAddress, m_peerPort);
}
void Udp::readData() {
    while (m_socket->hasPendingDatagrams()) {
        const auto datagram = m_socket->receiveDatagram();
        if (!datagram.isValid()) break;
        if (!m_peerAddress.isNull() &&
            (datagram.senderAddress() != m_peerAddress || datagram.senderPort() != m_peerPort)) continue;
        // One signal per datagram, including empty datagrams. Never readAll/merge.
        emit dataReceived(instanceId(), datagram.data());
    }
}
void Udp::doDisconnect() {
    m_socket->close();
    m_peerAddress.clear(); m_peerPort = 0;
    emit connectStatus(instanceId(), false, QString());
}
