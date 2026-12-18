#include "CommunicationBar.h"
#include "WaveControl.h"
#include "ui_WaveControl.h"
#include "WidgetCommands.h"

WaveControl::WaveControl(QWidget* parent) : QWidget(parent), ui(new Ui::WaveControl) {
    ui->setupUi(this);
    new CommunicationBar(this, 7);
}

WaveControl::~WaveControl() {
    delete ui;
}

void WaveControl::on_btnSetWaveControl_clicked() {
    WidgetCommands::send(this, 7, 1,
                         {{"beam", ui->leBeamMain->text()},
                          {"type", ui->leBeamTypeMain->text()},
                          {"frequency_hz", WidgetCommands::mhzToHz(ui->leFreqMain->text())},
                          {"azimuth_deg", ui->leAzimuthMain->text()},
                          {"elevation_deg", ui->lePitchMain->text()}});
}

void WaveControl::on_btnSetSubArray_clicked() {
    WidgetCommands::send(this, 7, 2,
                         {{"beam", ui->leSubBeam->text()},
                          {"subarray", ui->leSubArray->text()},
                          {"type", ui->leSubBeamType->text()},
                          {"channel", ui->leRfChannel->text()},
                          {"enabled", ui->leSubSwitch->text()}});
}
