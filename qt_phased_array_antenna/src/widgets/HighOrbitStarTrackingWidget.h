#pragma once

#include <QWidget>
namespace Ui { class HighOrbitStarTrackingWidget; }

class HighOrbitStarTrackingWidget : public QWidget
{
    Q_OBJECT

public:
    explicit HighOrbitStarTrackingWidget(QWidget* parent = nullptr);
    ~HighOrbitStarTrackingWidget();

private slots:
    void on_btnSatelliteSet_clicked();
    void on_btnWorkModeSet_clicked();
    void on_btnIfSet_clicked();

private:
    Ui::HighOrbitStarTrackingWidget* ui;
};
