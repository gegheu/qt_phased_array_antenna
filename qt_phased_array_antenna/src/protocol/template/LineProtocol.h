#pragma once

#include "IBusinessProtocol.h"

// A small, test-only wire format. Copy this class and replace the three messages
// with the peer's documented format. It is not registered in production.
class LineProtocol final : public IBusinessProtocol {
public:
    using IBusinessProtocol::IBusinessProtocol;

    Encoded buildRequest(const Request& request) override {
        if (request.page == 9) {
            if (request.kind == Request::Query &&
                (request.queryKeys.isEmpty() || request.queryKeys == QByteArray(1, char(0xA0))))
                return {"PERIOD?\n"};
            if (request.kind == Request::Operation && request.key == 3) {
                bool ok = false;
                const auto ms = request.fields.value("period_ms").toString().toUInt(&ok);
                if (ok && ms > 0) return {"SET " + QByteArray::number(ms) + '\n'};
                return {{}, 0, QStringLiteral("Invalid period")};
            }
        }
        return {{}, 0, QStringLiteral("Unsupported request")};
    }

    bool acceptsOutgoing(const QByteArray& bytes) const override {
        return bytes == "PERIOD?\n" || (bytes.startsWith("SET ") && bytes.endsWith('\n'));
    }

    void parseResponse(const QByteArray& bytes) override {
        for (char c : bytes) {
            if (c == '\n') {
                QByteArray line;
                line.swap(m_line);
                const bool validLength = !m_overflow;
                m_overflow = false;
                if (validLength) consume(line.trimmed());
            } else if (m_line.size() < 64) {
                m_line += c;
            } else if (!m_overflow) {
                m_overflow = true;
                emit protocolError(QStringLiteral("Line too long"));
            }
        }
    }

    void parseDatagram(const QByteArray& bytes) override {
        clearInput();
        parseResponse(bytes);
        clearInput();
    }

    void reset() override {
        clearInput();
        if (!m_hasPeriod) return;
        m_hasPeriod = false;
        DeviceData::DisplaySnapshot empty;
        empty.signal_receiver.emplace();
        emit snapshotReady(empty);
    }

private:
    void clearInput() { m_line.clear(); m_overflow = false; }

    void consume(const QByteArray& line) {
        if (!acceptsPage(9)) return;
        bool ok = false;
        const auto ms = line.mid(7).toUInt(&ok);
        if (!line.startsWith("PERIOD ") || !ok || !ms) {
            emit protocolError(QStringLiteral("Invalid period report"));
            return;
        }
        DeviceData::DisplaySnapshot snapshot;
        snapshot.signal_receiver.emplace().report_period = ms;
        m_hasPeriod = true;
        emit snapshotReady(snapshot);
    }

    QByteArray m_line;
    bool m_overflow = false;
    bool m_hasPeriod = false;
};
