#include "AntennaProtocol.h"
#include <QtEndian>

AntennaProtocol::AntennaProtocol(QObject* parent) : IProtocol(parent) {}

QByteArray AntennaProtocol::buildCommand(const QByteArray& data, const QVariantMap& para)
{
    if (data.size() > 0xFFFF) return {};
    QByteArray packet;
    packet.reserve(data.size() + 8);
    packet.append(char(ANTE_FRAMEHEAD1)).append(char(ANTE_FRAMEHEAD2));
    packet.append(char(para.value(ANTE_CMD).toUInt()));
    packet.append(char(data.size() >> 8)).append(char(data.size()));
    packet.append(data);
    packet.append(char(frameCheck(packet.mid(2), CheckType::Sum)));
    packet.append(char(ANTE_FRAMETAIL1)).append(char(ANTE_FRAMETAIL2));
    return packet;
}

void AntennaProtocol::parseResponse(const QByteArray& data)
{
    // The legacy response length includes command, length and checksum (4 bytes).
    if (data.size() < 8) return;
    const int length = qFromBigEndian<quint16>(data.constData() + 3);
    if (length < 4 || length + 4 > data.size()) return;
    AnteModuleFrame frame;
    frame.frameHead1 = quint8(data.at(0));
    frame.frameHead2 = quint8(data.at(1));
    frame.cmd = quint8(data.at(2));
    frame.frameLength = quint16(length);
    frame.data = data.mid(5, length - 4);
    frame.check = data.at(length + 1);
    frame.frameTail1 = quint8(data.at(length + 2));
    frame.frameTail2 = quint8(data.at(length + 3));
    emit AnteEvent(frame);
}
