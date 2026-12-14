#pragma once

#include "iProtocol.h"
#include <QSet>
#include "../data/DeviceData.h"

// Page IDs and named fields belong to the application. Wire commands, lengths,
// checksums and request tracking belong to each protocol instance.
class IBusinessProtocol : public IProtocol {
    Q_OBJECT
public:
    using IProtocol::IProtocol;

    // Standalone codecs have no filter. Bound codecs reject foreign pages before ACK or state changes.
    void setPages(const QSet<quint8>& pages) { m_pages = pages; }
    bool acceptsPage(quint8 page) const { return m_pages.isEmpty() || m_pages.contains(page); }

    struct Request {
        enum Kind { Operation, Query } kind;
        quint8 page;
        quint8 key = 0;
        QVariantMap fields;
        QByteArray queryKeys;
    };

    struct Encoded {
        QByteArray bytes;
        quint16 sequence = 0;
        QString error;
    };

    virtual Encoded buildRequest(const Request& request) = 0;
    virtual bool acceptsOutgoing(const QByteArray& frame) const override = 0;
    virtual void reset() override = 0;
    virtual void cancelRequest(quint16) {}
    // A stream parser must explicitly define how it handles independent UDP packets.
    virtual void parseDatagram(const QByteArray& data) override = 0;

    // Raw command building is opt-in for protocols with a legacy byte-level API.
    QByteArray buildCommand(const QByteArray&, const QVariantMap& = {}) override { return {}; }

signals:
    void snapshotReady(const DeviceData::DisplaySnapshot& snapshot);
    void responseReady(const QByteArray& frame);
    void operationResult(quint16 sequence, quint8 page, quint8 key, quint8 result, const QByteArray& readback);
    void requestUnconfirmed(quint16 sequence, quint8 page, quint8 command);
    void protocolError(const QString& error);

private:
    QSet<quint8> m_pages;
};
