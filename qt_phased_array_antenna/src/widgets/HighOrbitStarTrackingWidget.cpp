#include "CommunicationBar.h"
#include "HighOrbitStarTrackingWidget.h"
#include "ui_HighOrbitStarTracking.h"
#include "WidgetCommands.h"

HighOrbitStarTrackingWidget::HighOrbitStarTrackingWidget(QWidget* parent)
    : QWidget(parent), ui(new Ui::HighOrbitStarTrackingWidget) {
    ui->setupUi(this);
    new CommunicationBar(this, 8);
}

HighOrbitStarTrackingWidget::~HighOrbitStarTrackingWidget() {
    delete ui;
}

void HighOrbitStarTrackingWidget::on_btnIfSet_clicked() {
    WidgetCommands::send(this, 8, 3,
                         {{"channel", ui->leIfChannel->text()},
                          {"up_frequency_hz", ui->leIfUpFreq->text()},
                          {"down_frequency_hz", ui->leIfDownFreq->text()}});
}
void HighOrbitStarTrackingWidget::on_btnSatelliteSet_clicked() {
    WidgetCommands::send(this, 8, 1,
                         {{"name", ui->leSatelliteName->text()},
                          {"longitude_deg", ui->leSatelliteLongitude->text()},
                          {"latitude_deg", ui->leSatelliteLatitude->text()},
                          {"altitude_km", ui->leSatelliteHeight->text()}});
}
void HighOrbitStarTrackingWidget::on_btnWorkModeSet_clicked() {
    WidgetCommands::send(this, 8, 2,
                         {{"beam", ui->leBeamNo->text()},
                          {"type", ui->leBeamType->text()},
                          {"mode", ui->leWorkMode->currentIndex()}});
}
