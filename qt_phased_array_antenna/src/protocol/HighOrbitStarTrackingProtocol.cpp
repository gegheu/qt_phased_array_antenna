#include "HighOrbitStarTrackingProtocol.h"

HighOrbitStarTrackingProtocol::HighOrbitStarTrackingProtocol(QObject* parent)
    : IProtocol(parent)
{
}

QByteArray HighOrbitStarTrackingProtocol::buildCommand(const QByteArray& data, const QVariantMap& para)
{
    Q_UNUSED(para);
    return data;
}

void HighOrbitStarTrackingProtocol::parseResponse(const QByteArray& data)
{
    emit rawResponseReceived(data);
}
