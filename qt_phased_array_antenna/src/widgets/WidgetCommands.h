#pragma once
#include <QVariantMap>

class QWidget;
class QTextEdit;

namespace WidgetCommands {
double mhzToHz(const QString& text);
void send(QWidget* page, quint8 pageId, quint8 key, const QVariantMap& fields);
void logSerial(QTextEdit* log, const QByteArray& bytes, bool sent);
}
