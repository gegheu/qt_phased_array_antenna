#include "TcpConfigDialog.h"
#include "ui_TcpConfigDialog.h"
#include <QHostAddress>
#include <QIntValidator>
#include <QMessageBox>

TcpConfigDialog::TcpConfigDialog(QWidget* parent, bool showFormat) :
    QDialog(parent),
    ui(new Ui::TcpConfigDialog)
{
    ui->setupUi(this);
    setWindowTitle(QStringLiteral("网口配置"));
    ui->lineEditPort->setValidator(new QIntValidator(0, 65535, this));
    ui->lineEditLocalPort->setValidator(new QIntValidator(0, 65535, this));
    ui->lineEditLocalIP->setText(QStringLiteral("0.0.0.0"));
    ui->lineEditLocalPort->setText(QStringLiteral("0"));
    ui->layoutWidget_2->setVisible(showFormat);
    ui->okButton->setDefault(true);
    setMinimumWidth(390);
    ui->tcp_hex_Button->setChecked(true);
    connect(ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(ui->okButton, &QPushButton::clicked, this, &TcpConfigDialog::onAccepted);
    updateTransportFields();
}

TcpConfigDialog::~TcpConfigDialog()
{
    delete ui;
}

QString TcpConfigDialog::ipAddress() const
{
    return ui->lineEditIP->text().trimmed();
}

int TcpConfigDialog::port() const
{
    return ui->lineEditPort->text().toInt();
}

bool TcpConfigDialog::hexDisplay() const
{
    return ui->tcp_hex_Button->isChecked();
}

QString TcpConfigDialog::transport() const { return m_transport; }
QString TcpConfigDialog::localAddress() const { return ui->lineEditLocalIP->text().trimmed(); }
int TcpConfigDialog::localPort() const { return ui->lineEditLocalPort->text().toInt(); }

void TcpConfigDialog::setCurrentConfig(const QString& ip, int port, bool hexDisplay,
    const QString& transport, const QString& localAddress, int localPort)
{
    ui->lineEditIP->setText(ip);
    ui->lineEditPort->setText(port || transport == "udp" ? QString::number(port) : QString());
    m_transport = transport.toLower();
    updateTransportFields();
    ui->lineEditLocalIP->setText(localAddress);
    ui->lineEditLocalPort->setText(QString::number(localPort));
    ui->lineEditPort->setPlaceholderText(QStringLiteral("1 至 65535"));

    (hexDisplay ? ui->tcp_hex_Button : ui->tcp_ascii_Button)->setChecked(true);
}

void TcpConfigDialog::onAccepted()
{
    bool valid = ui->lineEditPort->hasAcceptableInput();
    if (transport() == QStringLiteral("udp")) {
        const bool receiveOnly = ipAddress().trimmed().isEmpty() && port() == 0;
        valid = valid && ui->lineEditLocalPort->hasAcceptableInput() &&
            !QHostAddress(localAddress()).isNull() &&
            (receiveOnly || (!QHostAddress(ipAddress()).isNull() && port() > 0));
    } else valid = valid && !ipAddress().trimmed().isEmpty() && port() > 0;
    if (!valid) {
        QMessageBox::warning(this, QStringLiteral("配置错误"), QStringLiteral("地址或端口无效"));
        return;
    }
    accept();
}

void TcpConfigDialog::updateTransportFields() {
    const bool udp = transport() == QStringLiteral("udp");
    ui->groupBox_2->setTitle(udp ? QStringLiteral("以太网 UDP") : QStringLiteral("以太网 TCP"));
    ui->lineEditIP->setPlaceholderText(udp ? QStringLiteral("目标 IP，留空且端口为 0 时仅接收")
                                           : QStringLiteral("目标 IP 或主机名"));
    for (QWidget* field : QList<QWidget*>{ui->labelLocalIP, ui->labelLocalPort,
                                         ui->lineEditLocalIP, ui->lineEditLocalPort}) {
        field->setEnabled(udp);
        field->setVisible(udp);
    }
    adjustSize();
}
