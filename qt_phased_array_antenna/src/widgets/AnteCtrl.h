#pragma once

#include <QWidget>
#include "CommunicationBar.h"

namespace Ui { class AnteCtrlClass; }

class AnteCtrl : public QWidget
{
    Q_OBJECT
public:
    explicit AnteCtrl(QWidget* parent = nullptr);
    ~AnteCtrl() override;
    void setDevice(ICommunication* device) { m_comm->setDevices(device); }

private:
    Ui::AnteCtrlClass* ui;
    CommunicationBar* m_comm;
    void sendOperation(quint8 key);
    QVariantMap businessFields(quint8 key) const;
    QByteArray legacyPayload(quint8 key) const;
};
