#include "ProtocolFactory.h"
#include "UiBusinessProtocol.h"
#include <QDebug>
#include <QRegularExpression>

namespace {
// One shared implementation of the UI field table, with two wire formats.
template<UiBusinessProtocol::Shell Format>
class Builtin final : public UiBusinessProtocol {
public:
    explicit Builtin(QObject* parent) : UiBusinessProtocol(Format, parent) {}
};
}

QVector<ProtocolFactory::Entry>& ProtocolFactory::registry() {
    static QVector<Entry> entries;
    return entries;
}

bool ProtocolFactory::add(const QString& id, const QString& label, Creator create) {
    const auto key = normalize(id);
    static const QRegularExpression valid(QStringLiteral("^[a-z0-9][a-z0-9._-]*$"));
    if (!valid.match(key).hasMatch()) {
        qWarning() << "Invalid business protocol ID" << id;
        return false;
    }
    for (const auto& existing : qAsConst(registry())) {
        if (existing.description.id == key) {
            qWarning() << "Duplicate business protocol ID" << key;
            return false;
        }
    }
    registry().append(Entry{{key, label.trimmed().isEmpty() ? key : label.trimmed()}, create});
    return true;
}

QVector<ProtocolFactory::Description> ProtocolFactory::protocols() {
    QVector<Description> result;
    for (const auto& entry : qAsConst(registry())) result.append(entry.description);
    return result;
}

IBusinessProtocol* ProtocolFactory::create(const QString& id, QObject* parent) {
    const auto key = normalize(id);
    for (const auto& entry : qAsConst(registry()))
        if (entry.description.id == key) return entry.create(parent);
    return nullptr;
}

namespace {
// Add production protocols here. Tests register their fixtures only in the test process.
const bool standard = ProtocolFactory::registerProtocol<Builtin<UiBusinessProtocol::Shell::Standard>>(
    QStringLiteral("standard"), QStringLiteral("标准协议 (7E)"));
const bool custom = ProtocolFactory::registerProtocol<Builtin<UiBusinessProtocol::Shell::Custom>>(
    QStringLiteral("custom"), QStringLiteral("自定义协议 (EB90 / AA55)"));
}
