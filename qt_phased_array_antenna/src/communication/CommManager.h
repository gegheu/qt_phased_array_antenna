#pragma once
#include <QObject>
#include <QMap>
#include <QPointer>
#include "TerminalModemProtocol.h"
#include "UiRoutes.h"
#include "UiBusinessProtocol.h"
#include "iProtocol.h"
#include "icommunication.h"
#include "AntennaProtocol.h"
#include "PowerProtocol.h"
#include "VFProtocol.h"
#include "NavigaProtocol.h"
#include "LEOTrackProtocol.h"
#include "WaveControlProtocol.h"
#include "HighOrbitStarTrackingProtocol.h"
#include "SatelliteSignalReceiverProtocol.h"

class CommunicationManager : public QObject {
    Q_OBJECT
public:
    // 单例模式接口
    static CommunicationManager& instance();

    // 资源注册接口
    enum class Reception { LegacyByHeader, ExplicitOnly };
    void addDevice(const QString& id, ICommunication* device, Reception reception = Reception::LegacyByHeader);
    void addProtocol(quint8 header, IProtocol* protocol);
    enum class ProtocolMode { Disabled, Standard, Test, Ui };
    // Select while disconnected. A test decoder must be explicitly supplied.
    bool selectProtocol(const QString& id, ProtocolMode mode, IProtocol* testProtocol = nullptr);
    TerminalModemProtocol* getStandardProtocol(const QString& id) const;
    qint64 sendStandardCommand(const QString& id, const QByteArray& body,
        const QVariantMap& parameters, QString* errStr = nullptr);
    bool configureUiProtocol(const QString& protocol, const UiPorts& ports, QString* error = nullptr);
    IBusinessProtocol* businessProtocol(const QString& id) const;
    UiBusinessProtocol* getUiProtocol(const QString& id) const;
    QString uiDevice(quint8 page) const { return m_ports.value(page); }
    QString uiProtocolId() const { return m_protocolId; }
    qint64 sendUiOperation(quint8 page, quint8 key, const QVariantMap& fields, QString* error = nullptr);
    qint64 sendUiQuery(quint8 page, const QByteArray& keys = {}, QString* error = nullptr);

    // 获取资源接口（供页签 UI 使用）
    ICommunication* getDevice(const QString& id) const;
    QStringList deviceIds() const { return m_devices.keys(); }
    qint64 sendFrame(const QString& id, const QByteArray& frame, QString* errStr = nullptr);
    AntennaProtocol* getAntennaProtocol() const { return m_antennaProtocol; }
    PowerProtocol* getPowerProtocol() const { return m_powerProtocol; }
    VFProtocol* getVFProtocol() const { return m_vfProtocol; }
    NavigaProtocol* getNavigaProtocol() const { return m_navigaProtocol; }
    LEOTrackProtocol* getLEOTrackProtocol() const { return m_leoTrackProtocol; }
    WaveControlProtocol* getWaveControlProtocol() const { return m_waveControlProtocol; }
    HighOrbitStarTrackingProtocol* getHighOrbitStarTrackingProtocol() const { return m_highOrbitStarTrackingProtocol; }
    SatelliteSignalReceiverProtocol* getSatelliteSignalReceiverProtocol() const { return m_satelliteSignalReceiverProtocol; }

private:
    void dispatch(const QString& id, const QByteArray& data, Reception reception, bool datagram);
    struct ProtocolSelection {
        ProtocolMode mode = ProtocolMode::Disabled;
        QPointer<IProtocol> protocol;
    };
    QMap<QString, ProtocolSelection> m_selectedProtocols;
    UiPorts m_ports;
    QString m_protocolId;
    void bindUiProtocol(const QString& id, IBusinessProtocol* protocol);
    qint64 sendUiRequest(const IBusinessProtocol::Request& request, QString* error);
    void clearProtocol(const QString& id);
    explicit CommunicationManager(QObject* parent = nullptr);

    QMap<QString, ICommunication*> m_devices;    // 设备池
    QMap<quint8, QPointer<IProtocol>> m_protocolMap;     // 协议表

    // 协议实例
    AntennaProtocol* m_antennaProtocol;
    PowerProtocol* m_powerProtocol;
    VFProtocol* m_vfProtocol;
    NavigaProtocol* m_navigaProtocol;
    LEOTrackProtocol* m_leoTrackProtocol;
    WaveControlProtocol* m_waveControlProtocol;
    HighOrbitStarTrackingProtocol* m_highOrbitStarTrackingProtocol;
    SatelliteSignalReceiverProtocol* m_satelliteSignalReceiverProtocol;

signals:
    void frameWritten(const QString& id, const QByteArray& bytes);
    void uiSnapshot(const QString& id, const DeviceData::DisplaySnapshot& snapshot);
    void uiOperationResult(const QString& id, quint16 sequence, quint8 page, quint8 key, quint8 result, const QByteArray& readback);
    void standardFrameReceived(const QString& id, const TerminalModemProtocol::Frame& frame);
    void standardProtocolError(const QString& id, const QString& error);
};
