#include "WaveControlProtocol.h"

WaveControlProtocol::WaveControlProtocol(QObject* parent)
    : IProtocol(parent)
{
}

QByteArray WaveControlProtocol::buildCommand(const QByteArray& data, const QVariantMap& para)
{
    Q_UNUSED(para);
    return data;
}

void WaveControlProtocol::parseResponse(const QByteArray& data)
{
    emit rawResponseReceived(data);
}
