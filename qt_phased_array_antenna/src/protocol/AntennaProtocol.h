#pragma once
#include "iProtocol.h"

#define ANTE_FRAMEHEAD1 0xEB
#define ANTE_FRAMEHEAD2 0x90
#define ANTE_FRAMETAIL1 0x14
#define ANTE_FRAMETAIL2 0x6F
#define ANTE_CMD "ANTE_CMD"

class AntennaProtocol : public IProtocol {
    Q_OBJECT
public:
    AntennaProtocol(QObject* parent = nullptr);
    QByteArray buildCommand(const QByteArray& data, const QVariantMap& para) override;
    void parseResponse(const QByteArray& data) override;

    struct AnteModuleFrame {
        quint8 frameHead1 = ANTE_FRAMEHEAD1;
        quint8 frameHead2 = ANTE_FRAMEHEAD2;
        quint8 cmd;
        quint16 frameLength;
        QByteArray data;
        qint8 check;
        quint8 frameTail1 = ANTE_FRAMETAIL1;
        quint8 frameTail2 = ANTE_FRAMETAIL2;
    };

signals:
    void AnteEvent(const AnteModuleFrame& packet);
};
