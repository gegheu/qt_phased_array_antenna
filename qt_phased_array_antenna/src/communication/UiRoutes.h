#pragma once

#include <QMap>
#include <QString>

using UiPorts = QMap<quint8, QString>;

// PAGE 01 is a local summary. Wire IDs for the other pages stay unchanged.
inline const UiPorts& serialPages() {
    static const UiPorts pages{{2, "LEO"}, {3, "VF"}, {4, "Navi"}, {5, "Power"},
                               {6, "Ante"}, {7, "Wave"}, {8, "HighOrbit"}, {9, "Receiver"}};
    return pages;
}

// Each subsystem owns one serial port and two independent network endpoints.
inline quint8 pageForPort(const QString& id) {
    const auto base = id.endsWith("_TCP") || id.endsWith("_UDP") ? id.left(id.size() - 4) : id;
    return serialPages().key(base);
}
