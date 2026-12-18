#pragma once
#include <QWidget>
#include "../data/DeviceData.h"

// Explicit bindings to existing controls. Call only from the widget's GUI thread.
namespace StatusDisplay {
void power(QWidget*, const DeviceData::PowerStatus&);
void navigation(QWidget*, const DeviceData::NavigationStatus&);
void antenna(QWidget*, const DeviceData::AntennaResponseInfo&);
void wave(QWidget*, const DeviceData::WaveControlStatus&);
void highOrbit(QWidget*, const DeviceData::HighOrbitStatus&);
void highOrbitCalculated(QWidget*, const DeviceData::HighOrbitCalculated&);
void signalReceiver(QWidget*, const DeviceData::SignalReceiverReadback&);
void home(QWidget*, const DeviceData::DisplaySnapshot&);
void homeLeo(QWidget*, const DeviceData::StagePointing&);
void leo(QWidget*, const DeviceData::LeoViewData&);
}
