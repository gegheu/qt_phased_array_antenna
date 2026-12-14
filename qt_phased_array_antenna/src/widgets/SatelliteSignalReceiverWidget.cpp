#include "CommunicationBar.h"
#include "SatelliteSignalReceiverWidget.h"
#include "ui_SatelliteSignalReceiver.h"
#include "WidgetCommands.h"
#include "CommManager.h"
#include <QMessageBox>

SatelliteSignalReceiverWidget::SatelliteSignalReceiverWidget(QWidget* parent)
    : QWidget(parent), ui(new Ui::SatelliteSignalReceiverWidget) {
    ui->setupUi(this);
    new CommunicationBar(this, 9);
    connect(ui->btn_work_set, &QPushButton::clicked, this, [this] { sendSetting(1); });
    connect(ui->btn_voltage_set, &QPushButton::clicked, this, [this] { sendSetting(2); });
    connect(ui->btn_report_set, &QPushButton::clicked, this, [this] { sendSetting(3); });
    connect(ui->btn_beacon_set, &QPushButton::clicked, this, [this] { sendSetting(4); });
    connect(ui->btn_detect_set, &QPushButton::clicked, this, [this] { sendSetting(5); });
    for (auto* button : {ui->btn_work_query, ui->btn_voltage_query, ui->btn_report_query})
        connect(button, &QPushButton::clicked, this, [this] { queryStatus(0xA0); });
    connect(ui->btn_beacon_query, &QPushButton::clicked, this, [this] { queryStatus(0xA1); });
    connect(ui->btn_detect_query, &QPushButton::clicked, this, [this] { queryStatus(0xA2); });
}

SatelliteSignalReceiverWidget::~SatelliteSignalReceiverWidget() {
    delete ui;
}

void SatelliteSignalReceiverWidget::sendSetting(quint8 key) {
    QVariantMap fields;
    switch (key) {
    case 1:
        fields = {{"mode", ui->rb_work_beacon->isChecked() ? 1 : 0}};
        break;
    case 2:
        fields = {{"enabled", ui->rb_voltage_on->isChecked() ? 1 : 0}};
        break;
    case 3:
        fields = {{"period_ms", ui->le_report_period->text()}};
        break;
    case 4:
        fields = {{"frequency_hz", WidgetCommands::mhzToHz(ui->le_beacon_set_freq->text())},
                  {"capture_hz", ui->le_beacon_set_capture_range->text()},
                  {"period_ms", ui->le_beacon_set_refresh_period->text()}};
        break;
    case 5:
        fields = {{"frequency_hz", WidgetCommands::mhzToHz(ui->le_detect_set_carrier_freq->text())},
                  {"symbol_rate_bd", ui->le_detect_set_symbol_rate->text()},
                  {"search_hz", ui->le_detect_set_search_range->text()},
                  {"rolloff", ui->le_detect_set_rolloff->text()},
                  {"period_ms", ui->le_detect_set_refresh_period->text()}};
        break;
    }
    WidgetCommands::send(this, 9, key, fields);
}

void SatelliteSignalReceiverWidget::queryStatus(quint8 key) {
    auto& manager = CommunicationManager::instance();
    if (manager.uiDevice(9).isEmpty()) return;
    QString error;
    if (manager.sendUiQuery(9, QByteArray(1, char(key)), &error) < 0)
        QMessageBox::warning(this, QStringLiteral("查询失败"), error);
}
