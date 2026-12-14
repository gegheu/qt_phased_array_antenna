#pragma once

#include <QWidget>
#include "CommunicationBar.h"

namespace Ui { class powerCtrlClass; }

class powerCtrl : public QWidget
{
    Q_OBJECT
public:
    explicit powerCtrl(QWidget* parent = nullptr);
    ~powerCtrl() override;
    void setDevice(ICommunication* device) { m_comm->setDevices(device); }

private:
    Ui::powerCtrlClass* ui;
    CommunicationBar* m_comm;
    void sendControl(quint8 selection, bool enabled);
};
