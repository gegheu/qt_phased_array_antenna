#include "NavigaProtocol.h"
#include <QDataStream>
#include <QDateTime>
#include <QtEndian>
#include <cstring>

NavigaProtocol::NavigaProtocol(QObject* parent) : IProtocol(parent) {}

QByteArray NavigaProtocol::buildCommand(const QByteArray& data, const QVariantMap&)
{
    return data;
}

void NavigaProtocol::parseFrame(QByteArray frame)
{
    parseResponse(frame);
}

void NavigaProtocol::parseResponse(const QByteArray& data)
{
    if (data.size() < NAVIGA_UPDATA_INFO_BUFFER_LENGTH ||
        qFromBigEndian<quint16>(data.constData()) != NAVIGA_UPDATA_INFO_HEAD ||
        quint8(data.at(2)) != NAVIGA_UPDATA_INFO_LENGTH) return;

    // The legacy header is big-endian. The payload uses little-endian 32-bit floats
    // and integers, with a 48-bit clock split into two independently encoded words.
    QDataStream in(data);
    in.setByteOrder(QDataStream::LittleEndian);
    in.setFloatingPointPrecision(QDataStream::SinglePrecision);
    in.skipRawData(3);
    NavigaStatusFrame status;
    quint32 extra, utcHigh;
    quint16 utcLow;
    qint32 longitude, latitude;
    in >> status.timeCount >> extra
       >> status.xAngularVelocity >> status.yAngularVelocity >> status.zAngularVelocity
       >> status.xAcceleration >> status.yAcceleration >> status.zAcceleration
       >> status.northSpeed >> status.skySpeed >> status.eastSpeed
       >> status.height >> longitude >> latitude >> status.roll >> status.yaw >> status.pitch
       >> utcHigh >> utcLow >> status.heaveDisplacement;
    if (in.status() != QDataStream::Ok) return;

    status.longitude = longitude / 10000000.0;
    status.latitude = latitude / 10000000.0;
    status.utcMs = (quint64(utcHigh) << SHORT_TYPE_NUM_BIT) | utcLow;
    status.beijingUtcMs = status.utcMs + BEIJING_TIME_ZONE * 3600000ULL;
    status.beijingTime = QDateTime::fromMSecsSinceEpoch(qint64(status.beijingUtcMs), Qt::UTC)
        .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));

    // The four extra bytes rotate by time slot. Other slots carry no known fields.
    switch ((status.timeCount % 200U) / 10U) {
    case WORK_MODE_SELF_TEST:
        status.hasWorkModeSelfTest = true;
        status.workMode = quint8(extra);
        status.selfTest = extra >> 8;
        break;
    case WORK_STATION:
        status.hasWorkStation = true;
        status.positionType = quint8(extra);
        status.positionOk = quint8(extra >> 8) != 0;
        status.headingOk = quint8(extra >> 16) != 0;
        status.satelliteCount = quint8(extra >> 24);
        break;
    case DEVICE_TEMP:
        status.hasDeviceTemp = true;
        std::memcpy(&status.deviceTemp, &extra, sizeof(float));
        break;
    case HDOP:
        status.hasHdop = true;
        std::memcpy(&status.hdop, &extra, sizeof(float));
        break;
    }
    emit navigaStatusReceived(status);
}
