#include "variableFreq.h"
#include <QMessageBox>
#include <QDateTime>
#include "ui_variableFreq.h"
#include "WidgetCommands.h"
#include "CommManager.h"
#include <QRegularExpression>

variableFreq::variableFreq(QWidget* parent) : QWidget(parent), ui(new Ui::variableFreq) {
    ui->setupUi(this);
    m_comm = new CommunicationBar(this, 3);
    connect(m_comm, &CommunicationBar::received, this, [this](const QByteArray& bytes) {
        if (!m_comm->isSerial()) {
            logNetworkBytes(bytes, false);
            return;
        }
        WidgetCommands::logSerial(ui->serialLogDisplay, bytes, false);
        updateSerialCounters(0, bytes.size());
    });
    for (auto* log : {ui->serialLogDisplay, ui->tcpLogDisplay}) log->setReadOnly(true);
    for (auto* counter : {ui->serialTxDisplay, ui->serialRxDisplay, ui->tx_display_tcp, ui->rx_display_tcp}) {
        counter->setReadOnly(true);
        counter->setLineWrapMode(QTextEdit::NoWrap);
    }
    for (auto* counter : {ui->serialTxDisplay, ui->tx_display_tcp})
        counter->setToolTip(QStringLiteral("已发送字节"));
    for (auto* counter : {ui->serialRxDisplay, ui->rx_display_tcp})
        counter->setToolTip(QStringLiteral("已接收字节"));
    updateSerialCounters(0, 0);
    updateNetworkCounters();
    connect(&CommunicationManager::instance(), &CommunicationManager::frameWritten, this,
            [this](const QString& id, const QByteArray& bytes) {
                if (id == QStringLiteral("VF")) {
                    WidgetCommands::logSerial(ui->serialLogDisplay, bytes, true);
                    updateSerialCounters(bytes.size(), 0);
                } else if (id == m_comm->deviceId()) {
                    logNetworkBytes(bytes, true);
                }
            });

    setWindowTitle(QStringLiteral("变频控制"));
    ui->serialSendDataCMD->addItem(QStringLiteral("接收频率设置"), VFProtocol::RxFreq);
    ui->serialSendDataCMD->addItem(QStringLiteral("发射频率设置"), VFProtocol::TxFreq);
    ui->serialSendDataCMD->setCurrentIndex(0);
}

variableFreq::~variableFreq() {
    delete ui;
}

bool variableFreq::getAndValidateFrequency(quint8 cmd, quint32& freqMHz) {
    QString freqText = ui->serialSendData->toPlainText().trimmed();
    if (freqText.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("警告"), QStringLiteral("频率为空"));
        return false;
    }

    bool ok;
    freqMHz = freqText.toUInt(&ok);
    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("警告"), QStringLiteral("频率格式错误"));
        return false;
    }

    quint32 clampedFreq = freqMHz;
    QString rangeStr;

    if (cmd == VFProtocol::RxFreq) {
        if (!VFProtocol::isValidRxFrequency(freqMHz)) {
            clampedFreq = VFProtocol::clampRxFrequency(freqMHz);
            rangeStr = QStringLiteral("接收频率范围: %1~%2 MHz").arg(RX_FREQ_MIN).arg(RX_FREQ_MAX);
        }
    } else if (cmd == VFProtocol::TxFreq) {
        if (!VFProtocol::isValidTxFrequency(freqMHz)) {
            clampedFreq = VFProtocol::clampTxFrequency(freqMHz);
            rangeStr = QStringLiteral("发射频率范围: %1~%2 MHz").arg(TX_FREQ_MIN).arg(TX_FREQ_MAX);
        }
    }

    if (!rangeStr.isEmpty()) {
        freqMHz = clampedFreq;
        QMessageBox::warning(this, QStringLiteral("频率超出范围"), rangeStr);
    }

    return true;
}

void variableFreq::on_serialSendButton_clicked() {
    auto& manager = CommunicationManager::instance();
    const quint8 cmd = quint8(ui->serialSendDataCMD->currentData().toInt());
    if (!manager.uiDevice(3).isEmpty()) {
        bool ok;
        const auto mhz = ui->serialSendData->toPlainText().trimmed().toUInt(&ok);
        if (!ok) {
            QMessageBox::warning(this, QStringLiteral("发送失败"), QStringLiteral("频率格式错误"));
            return;
        }
        WidgetCommands::send(this, 3, 1,
                             {{"direction", cmd == VFProtocol::RxFreq ? 1 : 2},
                              {"frequency_hz", QVariant::fromValue(quint64(mhz) * 1000000)}});
        return;
    }
    if (!m_comm->isConnected()) {
        QMessageBox::warning(this, QStringLiteral("发送失败"), QStringLiteral("请先打开本页通信接口"));
        return;
    }
    quint32 mhz;
    if (!getAndValidateFrequency(cmd, mhz)) return;
    QByteArray data;
    data.append(char(cmd)).append(char(mhz >> 8)).append(char(mhz));
    manager.sendFrame(m_comm->deviceId(), manager.getVFProtocol()->buildCommand(data));
}

void variableFreq::updateSerialCounters(qint64 sent, qint64 received) {
    m_serialTxNum += sent;
    m_serialRxNum += received;
    ui->serialTxDisplay->setText(QString::number(m_serialTxNum));
    ui->serialRxDisplay->setText(QString::number(m_serialRxNum));
}

void variableFreq::on_serialClearLogButton_clicked() {
    ui->serialLogDisplay->clear();
}

void variableFreq::on_serialClearCountButton_clicked() {
    m_serialTxNum = 0;
    m_serialRxNum = 0;
    updateSerialCounters(0, 0);
}

void variableFreq::appendNetworkLog(const QString& text) {
    ui->tcpLogDisplay->moveCursor(QTextCursor::End);
    ui->tcpLogDisplay->insertPlainText(QDateTime::currentDateTime().toString("HH:mm:ss ") + text + '\n');
}
void variableFreq::updateNetworkCounters() {
    ui->tx_display_tcp->setPlainText(QString::number(m_networkTx));
    ui->rx_display_tcp->setPlainText(QString::number(m_networkRx));
}
void variableFreq::on_tcpSendButton_clicked() {
    if (m_comm->isSerial() || !m_comm->isConnected()) {
        appendNetworkLog(QStringLiteral("发送失败：网口尚未打开"));
        return;
    }
    const QString text = ui->tcpSendDataEdit->text();
    QByteArray data;
    if (m_comm->hexDisplay()) {
        QString hex = text;
        hex.remove(QRegularExpression(QStringLiteral("\\s+")));
        if (hex.size() % 2 || hex.contains(QRegularExpression(QStringLiteral("[^0-9A-Fa-f]")))) {
            appendNetworkLog(QStringLiteral("发送失败：16进制应为完整字节"));
            return;
        }
        data = QByteArray::fromHex(hex.toLatin1());
    } else {
        for (QChar character : text)
            if (character.unicode() > 127) {
                appendNetworkLog(QStringLiteral("发送失败：ASCII数据含非ASCII字符"));
                return;
            }
        data = text.toLatin1();
    }
    if (data.isEmpty()) return;
    QString error;
    const qint64 written = CommunicationManager::instance().sendFrame(m_comm->deviceId(), data, &error);
    if (written < 0) {
        appendNetworkLog(QStringLiteral("发送失败：") + error);
        return;
    }
}

void variableFreq::logNetworkBytes(const QByteArray& bytes, bool sent) {
    if (sent)
        m_networkTx += bytes.size();
    else
        m_networkRx += bytes.size();
    updateNetworkCounters();
    appendNetworkLog((sent ? QStringLiteral("发送: ") : QStringLiteral("接收: ")) +
                     QString::fromLatin1(m_comm->hexDisplay() ? bytes.toHex(' ').toUpper() : bytes));
}

void variableFreq::on_tcpClearLogButton_clicked() {
    ui->tcpLogDisplay->clear();
}
void variableFreq::on_rxtx_clear_tcp_clicked() {
    m_networkTx = m_networkRx = 0;
    updateNetworkCounters();
}
void variableFreq::on_tcpClearTxDataButton_clicked() {
    ui->tcpSendDataEdit->clear();
}
