#pragma once
#include <QObject>
#include <QByteArray>
#include <QVariantMap>
#include <numeric>

//协议基类
class IProtocol : public QObject {
    Q_OBJECT
public:
    IProtocol(QObject* parent = nullptr) : QObject(parent) {};
    virtual QByteArray buildCommand(const QByteArray& data, const QVariantMap& para = {}) = 0;
    virtual void parseResponse(const QByteArray& data) = 0;

    virtual void reset() {}
    virtual bool acceptsOutgoing(const QByteArray&) const { return true; }
    virtual void parseDatagram(const QByteArray& data) { parseResponse(data); }

    enum class CheckType {
        Sum = 0x01
    };

    qint8 frameCheck(const QByteArray& data,CheckType type) {
        switch (type) {
        case CheckType::Sum:return std::accumulate(data.begin(), data.end(), qint8(0));
        default:
            return -1;
        }
    }
};
