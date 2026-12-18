#include "WidgetCommands.h"
#include "CommManager.h"
#include <QDateTime>
#include <QMessageBox>
#include <QTextEdit>
#include <limits>

double WidgetCommands::mhzToHz(const QString& text)
{
    bool ok;
    const double mhz = text.toDouble(&ok);
    return ok ? mhz * 1e6 : std::numeric_limits<double>::quiet_NaN();
}

void WidgetCommands::send(QWidget* page, quint8 pageId, quint8 key, const QVariantMap& fields)
{
    auto& manager = CommunicationManager::instance();
    if (manager.uiDevice(pageId).isEmpty()) return;
    QString error;
    if (manager.sendUiOperation(pageId, key, fields, &error) < 0)
        QMessageBox::warning(page, QStringLiteral("发送失败"), error);
}

void WidgetCommands::logSerial(QTextEdit* log, const QByteArray& bytes, bool sent)
{
    const auto timestamp = QDateTime::currentDateTime().toString("[yyyy-MM-dd HH:mm:ss]");
    log->setTextColor(sent ? Qt::blue : Qt::darkCyan);
    log->append(timestamp + (sent ? " SEND: " : " RECV: ") + QString::fromLatin1(bytes.toHex(' ').toUpper()));
    log->setTextColor(Qt::black);
    log->moveCursor(QTextCursor::End);
}
