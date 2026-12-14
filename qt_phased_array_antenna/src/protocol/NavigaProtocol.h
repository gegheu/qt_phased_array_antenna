#pragma once

#include "iProtocol.h"

class NavigaProtocol : public IProtocol
{
    Q_OBJECT

public:
    static constexpr quint16 NAVIGA_UPDATA_INFO_HEAD = 0xAA55;
    static constexpr quint8 NAVIGA_UPDATA_INFO_LENGTH = 0x4C;
    static constexpr quint8 NAVIGA_UPDATA_INFO_BUFFER_LENGTH = 0x50;
    static constexpr quint32 SHORT_TYPE_NUM_BIT = 16;
    static constexpr qint32 BEIJING_TIME_ZONE = 8;

    explicit NavigaProtocol(QObject* parent = nullptr);

    QByteArray buildCommand(const QByteArray& data, const QVariantMap& para = {}) override;
    void parseResponse(const QByteArray& data) override;

    // External usage interface.
    void parseFrame(QByteArray frame);

    struct NavigaStatusFrame {
        quint32 timeCount = 0;
        float xAngularVelocity = 0.0f;
        float yAngularVelocity = 0.0f;
        float zAngularVelocity = 0.0f;
        float xAcceleration = 0.0f;
        float yAcceleration = 0.0f;
        float zAcceleration = 0.0f;
        float northSpeed = 0.0f;
        float skySpeed = 0.0f;
        float eastSpeed = 0.0f;
        float height = 0.0f;
        double longitude = 0.0;
        double latitude = 0.0;
        float roll = 0.0f;
        float yaw = 0.0f;
        float pitch = 0.0f;
        quint64 utcMs = 0;
        quint64 beijingUtcMs = 0;
        QString beijingTime;
        qint16 heaveDisplacement = 0;
        bool hasWorkModeSelfTest = false;
        quint8 workMode = 0;
        quint32 selfTest = 0;
        bool hasWorkStation = false;
        quint8 positionType = 0;
        bool positionOk = false;
        bool headingOk = false;
        quint8 satelliteCount = 0;
        bool hasDeviceTemp = false;
        float deviceTemp = 0.0f;
        bool hasHdop = false;
        float hdop = 0.0f;
    };

private:
    enum NAVIGA_EXTER_DATA_INFO {
        WORK_MODE_SELF_TEST,
        WORK_STATION,
        DEVICE_TEMP,
        HDOP,
    };

signals:
    void navigaStatusReceived(const NavigaStatusFrame& status);
};

Q_DECLARE_METATYPE(NavigaProtocol::NavigaStatusFrame)
