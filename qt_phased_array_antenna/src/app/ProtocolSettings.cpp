#include "ProtocolSettings.h"
#include "ProtocolFactory.h"
#include <QSettings>

ProtocolSettings ProtocolSettings::load() {
    QSettings config(QStringLiteral("config.ini"), QSettings::IniFormat);
    config.beginGroup(QStringLiteral("UiProtocol"));
    ProtocolSettings settings;
    // Migrate the old version setting, never the old shared serial routing.
    const auto legacy = config.value("DeviceId").toString().trimmed();
    const auto fallback = legacy.isEmpty() ? QString() : QStringLiteral("standard");
    if (!config.contains("DeviceId") || !legacy.isEmpty())
        settings.protocol = ProtocolFactory::normalize(config.value("Protocol", config.value("Shell", fallback)).toString());
    for (auto it = settings.ports.begin(); it != settings.ports.end(); ++it) {
        const auto base = it.value();
        const auto fallbackPort = it.key() == 3 ? config.value("VfPort", legacy).toString() : base;
        const auto id = config.value("Ports/" + base, fallbackPort).toString();
        if (pageForPort(id) == it.key()) it.value() = id;
    }
    return settings;
}

bool ProtocolSettings::save() const {
    QSettings config(QStringLiteral("config.ini"), QSettings::IniFormat);
    config.beginGroup(QStringLiteral("UiProtocol"));
    config.remove("DeviceId");
    config.remove("Shell");
    config.setValue("Protocol", protocol);
    config.remove("VfPort");
    for (auto it = ports.cbegin(); it != ports.cend(); ++it)
        config.setValue("Ports/" + serialPages().value(it.key()), it.value());
    config.remove("RemoteLeo");
    config.remove("RemoteHighOrbitCalculated");
    config.sync();
    return config.status() == QSettings::NoError;
}
