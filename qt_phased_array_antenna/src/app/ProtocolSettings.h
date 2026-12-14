#pragma once

#include "UiRoutes.h"

struct ProtocolSettings {
    QString protocol;
    UiPorts ports = serialPages();

    static ProtocolSettings load();
    bool save() const;
};
