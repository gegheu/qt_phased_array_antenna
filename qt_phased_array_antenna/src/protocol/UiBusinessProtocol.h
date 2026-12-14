#pragma once
#include "IBusinessProtocol.h"
#include <QElapsedTimer>
#include <QMap>
#include <QTimer>

// UI_PROTOCOL_V0_1_DRAFT: host endpoint, independent of the old MCU field table.
class UiBusinessProtocol : public IBusinessProtocol {
    Q_OBJECT
public:
    enum class Shell { Standard, Custom };
    explicit UiBusinessProtocol(Shell shell, QObject* parent = nullptr);
    Shell shell() const { return m_shell; }
    // command=80: data is one encoded VALUE; page/key in parameters.
    // command=82: data is the requested status KEY list (empty = whole page).
    QByteArray buildCommand(const QByteArray& data, const QVariantMap& parameters = {}) override;
    void parseResponse(const QByteArray& data) override;
    void parseDatagram(const QByteArray& data) override;
    Encoded buildRequest(const Request& request) override;
    bool acceptsOutgoing(const QByteArray& frame) const override;
    void reset() override;
    void cancelRequest(quint16 sequence) override;
    quint16 lastSequence() const { return m_lastSequence; }
    QString lastError() const { return m_error; }
    const DeviceData::DisplaySnapshot& state() const { return m_state; }
    void expireRequests(int timeoutMs);
    static QByteArray operationValue(quint8 page, quint8 key, const QVariantMap& fields, QString* error = nullptr);
    static QByteArray frame(Shell shell, quint8 command, const QByteArray& body, bool downlink = true);
private:
    struct Pending { quint8 command, page, key; QElapsedTimer elapsed; };
    Shell m_shell;
    QByteArray m_input;
    bool m_inside = false;
    quint16 m_nextSequence = 1, m_lastSequence = 0;
    QString m_error;
    QMap<quint16, Pending> m_pending;
    QTimer* m_expiryTimer;
    DeviceData::DisplaySnapshot m_state;
    void consume(const QByteArray& raw);
    void consumeBody(quint8 command, const QByteArray& body);
    void fail(const QString& error);
};
