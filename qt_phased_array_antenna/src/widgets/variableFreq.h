#pragma once
#include <QWidget>
#include "CommunicationBar.h"

namespace Ui { class variableFreq; }

class variableFreq : public QWidget
{
    Q_OBJECT

public:
    explicit variableFreq(QWidget* parent = nullptr);
    ~variableFreq();

    void setDevice(ICommunication* device) { m_comm->setDevices(device); }

private slots:
    void on_serialSendButton_clicked();

    // 清空控制
    void on_serialClearLogButton_clicked();
    void on_serialClearCountButton_clicked();

    void on_tcpSendButton_clicked();
    void on_tcpClearLogButton_clicked();
    void on_rxtx_clear_tcp_clicked();
    void on_tcpClearTxDataButton_clicked();

private:
    void updateSerialCounters(qint64 sent, qint64 received);
    void appendNetworkLog(const QString& text);
    void updateNetworkCounters();
    void logNetworkBytes(const QByteArray& data, bool sent);
    bool getAndValidateFrequency(quint8 cmd, quint32& freqMHz);

    Ui::variableFreq* ui;

    CommunicationBar* m_comm;
    qint64 m_networkTx = 0, m_networkRx = 0;

    qint64 m_serialTxNum = 0, m_serialRxNum = 0;
};
