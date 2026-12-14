#include "SatelliteSignalReceiverProtocol.h"

SatelliteSignalReceiverProtocol::SatelliteSignalReceiverProtocol(QObject* parent)
    : IProtocol(parent)
{
}

QByteArray SatelliteSignalReceiverProtocol::buildCommand(const QByteArray& data, const QVariantMap& para)
{
    Q_UNUSED(para);
    return data;
}

void SatelliteSignalReceiverProtocol::parseResponse(const QByteArray& data)
{
    emit rawResponseReceived(data);
}
