#pragma once

#include "iProtocol.h"

class SatelliteSignalReceiverProtocol : public IProtocol
{
    Q_OBJECT

public:
    explicit SatelliteSignalReceiverProtocol(QObject* parent = nullptr);

    QByteArray buildCommand(const QByteArray& data, const QVariantMap& para = {}) override;
    void parseResponse(const QByteArray& data) override;

signals:
    void rawResponseReceived(const QByteArray& data);
};
