#include "LEOTrackProtocol.h"

LEOTrackProtocol::LEOTrackProtocol(QObject* parent)
    : IProtocol(parent)
{
}

QByteArray LEOTrackProtocol::buildCommand(const QByteArray& data, const QVariantMap& para)
{
    Q_UNUSED(para);
    return data;
}

void LEOTrackProtocol::parseResponse(const QByteArray& data)
{
    emit rawResponseReceived(data);
}
