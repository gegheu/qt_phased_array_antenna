#pragma once

#include "IBusinessProtocol.h"
#include <QVector>

class ProtocolFactory final {
public:
    struct Description { QString id, label; };

    // Register on the GUI thread before creating the main window.
    template<class T>
    static bool registerProtocol(const QString& id, const QString& label = {}) {
        return add(id, label, [](QObject* parent) -> IBusinessProtocol* { return new T(parent); });
    }

    static QVector<Description> protocols();
    static IBusinessProtocol* create(const QString& id, QObject* parent);
    static QString normalize(const QString& id) { return id.trimmed().toLower(); }

private:
    using Creator = IBusinessProtocol* (*)(QObject*);
    struct Entry { Description description; Creator create; };
    static QVector<Entry>& registry();
    static bool add(const QString& id, const QString& label, Creator create);
};
