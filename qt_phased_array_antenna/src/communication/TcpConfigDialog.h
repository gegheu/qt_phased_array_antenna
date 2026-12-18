#pragma once

#include <QDialog>

namespace Ui {
    class TcpConfigDialog;
}

class TcpConfigDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TcpConfigDialog(QWidget* parent = nullptr, bool showFormat = true);
    ~TcpConfigDialog();

    QString ipAddress() const;
    int port() const;
    bool hexDisplay() const;
    QString transport() const;
    QString localAddress() const;
    int localPort() const;

    void setCurrentConfig(const QString& ip, int port, bool hexDisplay,
        const QString& transport = QStringLiteral("tcp"),
        const QString& localAddress = QStringLiteral("0.0.0.0"), int localPort = 0);

private slots:
    void onAccepted();
    void updateTransportFields();

private:
    QString m_transport = QStringLiteral("tcp");
    Ui::TcpConfigDialog* ui;
};
