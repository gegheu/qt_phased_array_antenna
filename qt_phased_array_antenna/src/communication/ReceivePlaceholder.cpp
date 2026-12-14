#include "ReceivePlaceholder.h"
#include <QThread>

ReceivePlaceholder::ReceivePlaceholder(QObject* parent) : QObject(parent)
{
    qRegisterMetaType<DeviceData::DisplaySnapshot>("DeviceData::DisplaySnapshot");
}

void ReceivePlaceholder::start()
{
    Q_ASSERT(QThread::currentThread() == thread());
    m_running = true;
}

void ReceivePlaceholder::stop()
{
    Q_ASSERT(QThread::currentThread() == thread());
    m_running = false;
    ++m_generation;
}

void ReceivePlaceholder::submitDecodedSnapshot(const DeviceData::DisplaySnapshot& snapshot)
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (!m_running) return;
    QMetaObject::invokeMethod(this, [this, snapshot, generation = m_generation] {
        if (m_running && generation == m_generation) emit snapshotReady(snapshot);
    }, Qt::QueuedConnection);
}
