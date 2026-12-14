#include "AnteCtrl.h"
#include "ui_AnteCtrl.h"
#include "WidgetCommands.h"
#include "CommManager.h"
#include <QDataStream>
#include <QMessageBox>

AnteCtrl::AnteCtrl(QWidget* parent) : QWidget(parent), ui(new Ui::AnteCtrlClass) {
    ui->setupUi(this);
    m_comm = new CommunicationBar(this, 6);
    for (int i = 1; i <= 8; ++i) ui->beam_sel->addItem(QString::number(i));
    for (int i = 1; i <= 14; ++i) ui->subarray_sel->addItem(QString::number(i));
    ui->send_ante_Button->setChecked(true);
    ui->ante_recv_log->setReadOnly(true);
    ui->ante_recv_log->setFont(QFont("Consolas", 9));
    connect(m_comm, &CommunicationBar::received, this,
            [this](const QByteArray& bytes) { WidgetCommands::logSerial(ui->ante_recv_log, bytes, false); });

    const auto bind = [this](QPushButton* button, quint8 key) {
        connect(button, &QPushButton::clicked, this, [this, key] { sendOperation(key); });
    };
    bind(ui->spkg_send, 1);
    bind(ui->dtdyx_send, 2);
    bind(ui->yxsjjzz_write_send, 3);
    bind(ui->yxsjjzz_read_send, 4);
    bind(ui->yxsjkzm_write_send, 5);
    bind(ui->yxsjkzm_read_send, 6);
    bind(ui->fxjqkzm_write_send, 7);
    bind(ui->fxjqkzm_read_send, 8);
    bind(ui->open_uart_11, 9);
}

AnteCtrl::~AnteCtrl() {
    delete ui;
}

void AnteCtrl::sendOperation(quint8 key) {
    auto& manager = CommunicationManager::instance();
    if (!manager.uiDevice(6).isEmpty()) {
        WidgetCommands::send(this, 6, key, businessFields(key));
        return;
    }
    if (!m_comm->isConnected()) {
        QMessageBox::warning(this, QStringLiteral("发送失败"), QStringLiteral("请先打开本页通信接口"));
        return;
    }

    const auto frame = manager.getAntennaProtocol()->buildCommand(legacyPayload(key), {{ANTE_CMD, key}});
    WidgetCommands::logSerial(ui->ante_recv_log, frame, true);
    manager.sendFrame(m_comm->deviceId(), frame);
}

QByteArray AnteCtrl::legacyPayload(quint8 key) const {
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::BigEndian);
    const auto byte = [](QLineEdit* edit) { return quint8(edit->text().toUInt(nullptr, 16)); };
    const auto word = [](QLineEdit* edit) { return quint16(edit->text().toUInt(nullptr, 16)); };
    if (key == 1 || key == 2) {
        out << quint8(ui->send_ante_Button->isChecked() ? 1 : 2) << quint8(ui->beam_sel->currentIndex() + 1)
            << quint8(ui->subarray_sel->currentIndex() + 1);
    }
    switch (key) {
    case 1:
        out << word(ui->spkg_sptd) << byte(ui->spkg_spkg);
        break;
    case 2:
        out << word(ui->dtd_wz) << word(ui->dtd_yxsjm);
        break;
    case 3:
        out << byte(ui->yxsjjzz_write_id) << word(ui->yxsjjzz_write_num);
        break;
    case 4:
        out << byte(ui->yxsjjzz_read_id);
        break;
    case 5:
        out << word(ui->yxsjkzm_write_num);
        break;
    case 6:
        break; // No payload.
    case 7:
        out << byte(ui->fxjqkzm_write_id) << word(ui->fxjqkzm_write_num);
        break;
    case 8:
        out << byte(ui->fxjqkzm_read_id);
        break;
    case 9:
        out << quint16(ui->bszx_pl->text().toUInt()) << qint16(ui->bszx_fwj->text().toInt())
            << qint16(ui->bszx_fyj->text().toInt());
        break;
    }
    return data;
}

QVariantMap AnteCtrl::businessFields(quint8 key) const {
    // Draft direction is 1=receive, 2=transmit; the old encoder used another convention.
    QVariantMap fields{{"antenna", ui->recv_ante_Button->isChecked() ? 1 : 2},
                       {"beam", ui->beam_sel->currentIndex() + 1},
                       {"subarray", ui->subarray_sel->currentIndex() + 1}};
    auto hex = [](QLineEdit* edit) -> QVariant {
        bool ok;
        auto value = edit->text().trimmed().toULongLong(&ok, 16);
        return ok ? QVariant(value) : QVariant(QStringLiteral("invalid"));
    };
    switch (key) {
    case 1:
        fields["channel"] = hex(ui->spkg_sptd);
        fields["action"] = hex(ui->spkg_spkg);
        break;
    case 2:
        fields["channel"] = hex(ui->dtd_wz);
        fields["code"] = hex(ui->dtd_yxsjm);
        break;
    case 3:
        fields["table"] = hex(ui->yxsjjzz_write_id);
        fields["value"] = hex(ui->yxsjjzz_write_num);
        break;
    case 4:
        fields["table"] = hex(ui->yxsjjzz_read_id);
        break;
    case 5:
        fields["code"] = hex(ui->yxsjkzm_write_num);
        break;
    case 7:
        fields["table"] = hex(ui->fxjqkzm_write_id);
        fields["code"] = hex(ui->fxjqkzm_write_num);
        break;
    case 8:
        fields["table"] = hex(ui->fxjqkzm_read_id);
        break;
    case 9: {
        fields["frequency_hz"] = WidgetCommands::mhzToHz(ui->bszx_pl->text());
        fields["azimuth_deg"] = ui->bszx_fwj->text();
        fields["elevation_deg"] = ui->bszx_fyj->text();
        break;
    }
    }
    return fields;
}
