#include "CommManager.h"

#include "Udp.h"
#include "ProtocolFactory.h"
#include <QDebug>

CommunicationManager& CommunicationManager::instance() {
    static CommunicationManager _instance;
    return _instance;
}

CommunicationManager::CommunicationManager(QObject* parent) : QObject(parent) {
    // 1. 初始化固有的协议实例
    m_antennaProtocol = new AntennaProtocol(this);
    m_powerProtocol = new PowerProtocol(this);
    m_vfProtocol = new VFProtocol(this);
    m_navigaProtocol = new NavigaProtocol(this);
    m_leoTrackProtocol = new LEOTrackProtocol(this);
    m_waveControlProtocol = new WaveControlProtocol(this);
    m_highOrbitStarTrackingProtocol = new HighOrbitStarTrackingProtocol(this);
    m_satelliteSignalReceiverProtocol = new SatelliteSignalReceiverProtocol(this);

    // 2. 注册协议映射关系
    addProtocol(0xEB, m_antennaProtocol);
    addProtocol(0x1A, m_powerProtocol);
    addProtocol(0x5A, m_vfProtocol);
    addProtocol(0xAA, m_navigaProtocol);
    // LEO/Wave/HighOrbit/Satellite protocols are instantiated but not registered
    // until their concrete frame headers are defined.
}

void CommunicationManager::addDevice(const QString& id, ICommunication* device, Reception reception) {
    if (!device) return;
    if (auto* previous = m_devices.value(id, nullptr)) {
        QObject::disconnect(previous, nullptr, this, nullptr);
        clearProtocol(id);
    }
    m_devices.insert(id, device);
    connect(device, &QObject::destroyed, this, [this, id, device]() {
        if (m_devices.value(id) == device) {
            m_devices.remove(id);
            clearProtocol(id);
        }
    });
    connect(device, &ICommunication::connectStatus, this, [this, id](const QString&, bool, const QString&) {
        if (auto protocol = m_selectedProtocols.value(id).protocol) protocol->reset();
    });

    const bool datagram = qobject_cast<Udp*>(device) != nullptr;
    connect(device, &ICommunication::dataReceived, this,
            [this, id, device, reception, datagram](const QString& instanceId, const QByteArray& data) {
                if (getDevice(id) != device || device->instanceId() != instanceId || data.isEmpty()) return;
                dispatch(id, data, reception, datagram);
            });
}

void CommunicationManager::addProtocol(quint8 header, IProtocol* protocol) {
    if (protocol) m_protocolMap.insert(header, protocol);
}

ICommunication* CommunicationManager::getDevice(const QString& id) const {
    return m_devices.value(id, nullptr);
}

qint64 CommunicationManager::sendFrame(const QString& id, const QByteArray& frame, QString* errStr) {
    if (errStr) errStr->clear();

    if (frame.isEmpty()) {
        if (errStr) *errStr = QStringLiteral("frame is empty");
        return -1;
    }

    const auto selected = m_selectedProtocols.constFind(id);
    if (selected != m_selectedProtocols.cend()) {
        if (!selected->protocol || selected->mode == ProtocolMode::Disabled ||
            !selected->protocol->acceptsOutgoing(frame)) {
            if (errStr) *errStr = QStringLiteral("frame does not match selected protocol: %1").arg(id);
            return -1;
        }
    }

    ICommunication* device = getDevice(id);
    if (!device) {
        if (errStr) *errStr = QStringLiteral("device is not registered: %1").arg(id);
        return -1;
    }

    if (!device->isConnected()) {
        if (errStr) *errStr = QStringLiteral("device is not connected: %1").arg(id);
        return -1;
    }

    qint64 written = device->write(frame);
    if (written > 0) emit frameWritten(id, frame.left(int(written)));
    if (written < 0 && errStr) {
        *errStr = QStringLiteral("send failed: %1").arg(id);
    }
    return written;
}

void CommunicationManager::dispatch(const QString& id, const QByteArray& data, Reception reception,
                                    bool datagram) {
    const auto selected = m_selectedProtocols.constFind(id);
    if (selected == m_selectedProtocols.cend()) {
        if (reception == Reception::LegacyByHeader) {
            if (auto* protocol = m_protocolMap.value(quint8(data.front())).data()) protocol->parseResponse(data);
        }
        return;
    }

    auto* protocol = selected->protocol.data();
    if (!protocol || selected->mode == ProtocolMode::Disabled) return;
    if (datagram)
        protocol->parseDatagram(data);
    else
        protocol->parseResponse(data);
}

void CommunicationManager::clearProtocol(const QString& id) {
    const auto selected = m_selectedProtocols.take(id);
    if ((selected.mode == ProtocolMode::Standard || selected.mode == ProtocolMode::Ui) && selected.protocol) {
        selected.protocol->reset();
        QObject::disconnect(selected.protocol, nullptr, this, nullptr);
        selected.protocol->deleteLater();
    }
    for (auto it = m_ports.begin(); it != m_ports.end();) {
        if (it.value() == id) it = m_ports.erase(it);
        else ++it;
    }
    if (m_ports.isEmpty()) m_protocolId.clear();
}

bool CommunicationManager::selectProtocol(const QString& id, ProtocolMode mode, IProtocol* testProtocol) {
    auto* device = getDevice(id);
    if (!device || device->isConnected() || device->isConnecting()) return false;
    if (mode == ProtocolMode::Ui) return false; // Business protocols are configured per page.
    if (mode == ProtocolMode::Test) {
        if (!testProtocol || qobject_cast<TerminalModemProtocol*>(testProtocol)) return false;
        for (auto it = m_selectedProtocols.cbegin(); it != m_selectedProtocols.cend(); ++it)
            if (it.key() != id && it.value().protocol == testProtocol) return false;
    }
    clearProtocol(id);
    ProtocolSelection selected;
    selected.mode = mode;
    if (mode == ProtocolMode::Standard) {
        auto* protocol = new TerminalModemProtocol(this);
        selected.protocol = protocol;
        connect(protocol, &TerminalModemProtocol::frameReceived, this,
                [this, id](const TerminalModemProtocol::Frame& frame) { emit standardFrameReceived(id, frame); });
        connect(protocol, &TerminalModemProtocol::protocolError, this,
                [this, id](const QString& error) { emit standardProtocolError(id, error); });
        connect(protocol, &TerminalModemProtocol::responseReady, this, [this, id](const QByteArray& frame) {
            QString error;
            if (sendFrame(id, frame, &error) != frame.size()) {
                if (error.isEmpty()) error = QStringLiteral("incomplete proactive acknowledgement write");
                emit standardProtocolError(id, error);
            }
        });
    } else if (mode == ProtocolMode::Test)
        selected.protocol = testProtocol;
    m_selectedProtocols.insert(id, selected);
    return true;
}

TerminalModemProtocol* CommunicationManager::getStandardProtocol(const QString& id) const {
    const auto selected = m_selectedProtocols.value(id);
    return selected.mode == ProtocolMode::Standard
               ? qobject_cast<TerminalModemProtocol*>(selected.protocol.data())
               : nullptr;
}

qint64 CommunicationManager::sendStandardCommand(const QString& id, const QByteArray& body,
                                                 const QVariantMap& parameters, QString* errStr) {
    if (errStr) errStr->clear();
    auto* protocol = getStandardProtocol(id);
    if (!protocol) {
        if (errStr) *errStr = QStringLiteral("standard protocol is not selected");
        return -1;
    }
    const auto frame = protocol->buildCommand(body, parameters);
    if (frame.isEmpty()) {
        if (errStr) *errStr = protocol->lastError();
        return -1;
    }
    return sendFrame(id, frame, errStr);
}

void CommunicationManager::bindUiProtocol(const QString& id, IBusinessProtocol* protocol) {
    protocol->setParent(this);
    m_selectedProtocols.insert(id, {ProtocolMode::Ui, protocol});
    connect(protocol, &IBusinessProtocol::snapshotReady, this,
            [this, id](const DeviceData::DisplaySnapshot& s) { emit uiSnapshot(id, s); });
    connect(protocol, &IBusinessProtocol::operationResult, this,
            [this, id](quint16 seq, quint8 page, quint8 key, quint8 result, const QByteArray& data) {
                emit uiOperationResult(id, seq, page, key, result, data);
            });
    connect(protocol, &IBusinessProtocol::responseReady, this, [this, id](const QByteArray& frame) {
        QString error;
        if (sendFrame(id, frame, &error) != frame.size()) qWarning() << "UI ACK write failed" << id << error;
    });
    connect(protocol, &IBusinessProtocol::protocolError, this,
            [id](const QString& error) { qDebug() << "UI protocol" << id << error; });
    connect(protocol, &IBusinessProtocol::requestUnconfirmed, this,
            [id](quint16 seq, quint8 page, quint8 command) {
                qDebug() << "UI request unconfirmed" << id << seq << page << command;
            });
}

IBusinessProtocol* CommunicationManager::businessProtocol(const QString& id) const {
    const auto selected = m_selectedProtocols.value(id);
    return selected.mode == ProtocolMode::Ui ? qobject_cast<IBusinessProtocol*>(selected.protocol.data()) : nullptr;
}

UiBusinessProtocol* CommunicationManager::getUiProtocol(const QString& id) const {
    return qobject_cast<UiBusinessProtocol*>(businessProtocol(id));
}

bool CommunicationManager::configureUiProtocol(const QString& protocol, const UiPorts& ports, QString* error) {
    if (error) error->clear();
    auto reject = [error](const QString& reason) {
        if (error) *error = reason;
        return false;
    };
    const QString name = ProtocolFactory::normalize(protocol);
    const UiPorts next = name.isEmpty() ? UiPorts{} : ports;
    if (!name.isEmpty() && next.isEmpty()) return reject(QStringLiteral("没有可用端口"));
    QMap<QString, QSet<quint8>> pages;
    for (auto it = next.cbegin(); it != next.cend(); ++it) {
        const auto& id = it.value();
        const auto page = it.key();
        if (!serialPages().contains(page) || !getDevice(id))
            return reject(QStringLiteral("无效的页面或端口 %1").arg(id));
        if (const auto owner = pageForPort(id); owner && owner != page)
            return reject(QStringLiteral("接口 %1 只能由所属页面使用").arg(id));
        pages[id].insert(page);
    }
    QSet<QString> changed;
    for (const auto page : serialPages().keys()) {
        const auto old = m_ports.value(page);
        const auto target = next.value(page);
        if (old == target && name == m_protocolId) continue;
        if (!old.isEmpty()) changed.insert(old);
        if (!target.isEmpty()) changed.insert(target);
    }

    // One version for all pages. Stage every new instance before replacing any decoder.
    QStringList open;
    for (const auto& id : changed)
        if (const auto* device = getDevice(id); device && (device->isConnected() || device->isConnecting()))
            open.append(id);
    if (!open.isEmpty()) {
        open.sort();
        return reject(QStringLiteral("请先关闭以下端口再切换，当前设置保持不变。\n%1").arg(open.join(QStringLiteral("、"))));
    }
    QObject pending;
    QMap<QString, IBusinessProtocol*> replacements;
    for (const auto& id : changed) {
        if (!pages.contains(id)) continue;
        auto* codec = ProtocolFactory::create(name, &pending);
        if (!codec) return reject(QStringLiteral("无法加载协议 %1").arg(name));
        codec->setPages(pages.value(id));
        replacements.insert(id, codec);
    }
    for (const auto& id : changed) {
        clearProtocol(id);
        if (auto* codec = replacements.value(id)) bindUiProtocol(id, codec);
    }
    m_ports = next;
    m_protocolId = name;
    return true;
}

qint64 CommunicationManager::sendUiRequest(const IBusinessProtocol::Request& request, QString* error) {
    if (error) error->clear();
    const auto id = uiDevice(request.page);
    auto* protocol = businessProtocol(id);
    auto* device = getDevice(id);
    if (!protocol || !device || !device->isConnected()) {
        if (error) *error = QStringLiteral("业务连接未打开");
        return -1;
    }
    const auto encoded = protocol->buildRequest(request);
    if (encoded.bytes.isEmpty() || !encoded.error.isEmpty()) {
        if (error) *error = encoded.error.isEmpty() ? QStringLiteral("协议未生成报文") : encoded.error;
        return -1;
    }
    const auto written = sendFrame(id, encoded.bytes, error);
    if (written != encoded.bytes.size()) {
        protocol->cancelRequest(encoded.sequence);
        if (error && error->isEmpty()) *error = QStringLiteral("报文未完整发送");
        return -1;
    }
    return written;
}

qint64 CommunicationManager::sendUiOperation(quint8 page, quint8 key, const QVariantMap& fields, QString* error) {
    return sendUiRequest({IBusinessProtocol::Request::Operation, page, key, fields, {}}, error);
}

qint64 CommunicationManager::sendUiQuery(quint8 page, const QByteArray& keys, QString* error) {
    return sendUiRequest({IBusinessProtocol::Request::Query, page, 0, {}, keys}, error);
}
