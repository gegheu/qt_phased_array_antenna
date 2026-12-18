#include "powerCtrl.h"
#include "ui_powerCtrl.h"
#include "WidgetCommands.h"
#include "CommManager.h"
#include <QMessageBox>

powerCtrl::powerCtrl(QWidget* parent)
    : QWidget(parent), ui(new Ui::powerCtrlClass)
{
    ui->setupUi(this);
    m_comm = new CommunicationBar(this, 5);
    setWindowTitle(QStringLiteral("相控阵电源控制"));
    const auto bind = [this](QPushButton* on, QPushButton* off, quint8 mask) {
        connect(on, &QPushButton::clicked, this, [this, mask] { sendControl(mask, true); });
        connect(off, &QPushButton::clicked, this, [this, mask] { sendControl(mask, false); });
    };
    bind(ui->antennaModuleOpen, ui->antennaModuleClose, 0x01);
    bind(ui->vfoModuleOpen, ui->vfoModuleClose, 0x02);
    bind(ui->mainModuleOpen, ui->mainModuleClose, 0x04);
    bind(ui->thermalModuleOpen, ui->thermalModuleClose, 0x08);
    bind(ui->imuModuleOpen, ui->imuModuleClose, 0x10);
    bind(ui->trackerModuleOpen, ui->trackerModuleClose, 0x20);
    bind(ui->allOpenButton, ui->allCloseButton, 0x3F);
}

powerCtrl::~powerCtrl()
{
    delete ui;
}

void powerCtrl::sendControl(quint8 selection, bool enabled)
{
    auto& manager = CommunicationManager::instance();
    const int outputs = enabled ? selection : 0;
    if (!manager.uiDevice(5).isEmpty()) {
        WidgetCommands::send(this, 5, 1, {{"selection", selection}, {"outputs", outputs}});
        return;
    }
    if (!m_comm->isConnected()) {
        QMessageBox::warning(this, QStringLiteral("发送失败"), QStringLiteral("请先打开本页通信接口"));
        return;
    }

    // The legacy command always specifies all six outputs, including unselected channels.
    QByteArray data;
    for (int i = 0; i < 6; ++i)
        data.append(char(outputs & (1 << i) ? PowerProtocol::getChannelOpenValue(i)
                                           : PowerProtocol::getChannelCloseValue(i)));
    manager.sendFrame(m_comm->deviceId(), manager.getPowerProtocol()->buildCommand(data));
}
