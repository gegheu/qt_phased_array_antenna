#pragma once
#include <QMainWindow>
#include "ReceivePlaceholder.h"
#include "ProtocolSettings.h"

class QComboBox;
class CommunicationBar;

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;
    ReceivePlaceholder* receiver() const { return m_receiver; }

private:
    Ui::MainWindow* ui;
    ReceivePlaceholder* m_receiver = nullptr;
    QList<QWidget*> m_pages;
    ProtocolSettings m_settings;
    QString m_terminalDevice;
    QComboBox* m_version = nullptr;
    QList<CommunicationBar*> m_bars;

    void changeSettings(const ProtocolSettings& next);

    void updateProtocolControls();
    bool activateProtocol(const ProtocolSettings& settings, QString* error);
    void initCommunicationSystem();
    void initNormalizedDisplay();
    void initUiBusinessProtocol();
    void applySnapshot(const DeviceData::DisplaySnapshot& snapshot);
};
