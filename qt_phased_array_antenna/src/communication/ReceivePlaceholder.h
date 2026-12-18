#pragma once
#include <QObject>
#include "../data/DeviceData.h"

// Queue already-decoded values on the owner thread. Stop invalidates pending deliveries.
class ReceivePlaceholder : public QObject {
    Q_OBJECT
public:
    explicit ReceivePlaceholder(QObject* parent = nullptr);
    bool isRunning() const { return m_running; }
public slots:
    void start();
    void stop();
    void submitDecodedSnapshot(const DeviceData::DisplaySnapshot& snapshot);
signals:
    void snapshotReady(const DeviceData::DisplaySnapshot& snapshot);
private:
    quint64 m_generation = 0;
    bool m_running = false;
};
