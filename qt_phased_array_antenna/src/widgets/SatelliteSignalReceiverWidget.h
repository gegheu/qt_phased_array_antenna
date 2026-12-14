#pragma once

#include <QWidget>
namespace Ui { class SatelliteSignalReceiverWidget; }

class SatelliteSignalReceiverWidget : public QWidget
{
    Q_OBJECT

public:
    explicit SatelliteSignalReceiverWidget(QWidget* parent = nullptr);
    ~SatelliteSignalReceiverWidget();

private:
    void sendSetting(quint8 key);
    void queryStatus(quint8 key);
    Ui::SatelliteSignalReceiverWidget* ui;
};
