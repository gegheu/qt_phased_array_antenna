#pragma once

#include "iProtocol.h"

class HighOrbitStarTrackingProtocol : public IProtocol
{
    Q_OBJECT

public:
    explicit HighOrbitStarTrackingProtocol(QObject* parent = nullptr);

    QByteArray buildCommand(const QByteArray& data, const QVariantMap& para = {}) override;
    void parseResponse(const QByteArray& data) override;

signals:
    void rawResponseReceived(const QByteArray& data);
};
