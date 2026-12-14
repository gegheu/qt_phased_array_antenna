#pragma once

#include "../data/DeviceData.h"
#include <QElapsedTimer>
#include <QMap>
#include <QTimer>
#include <QWidget>

namespace Ui { class TaskTrajectoryDisplay; }

class LEOTrackPage : public QWidget
{
    Q_OBJECT
public:
    explicit LEOTrackPage(QWidget* parent = nullptr);
    ~LEOTrackPage() override;
    void applySnapshot(const DeviceData::LeoViewData& state);
    bool loadEphFile(const QString& filePath);

signals:
    void pointingChanged(const DeviceData::StagePointing& pointing);

private slots:
    void on_btnBrowseFile_clicked();
    void on_btnClearFile_clicked();
    void on_btnRealtime_clicked();
    void on_btnReplay_clicked();
    void refreshAt(qint64 utcMs);

private:
    enum class Mode { Live, File, Replay };
    void showEphemeris(Mode mode);
    void setMode(Mode mode);
    void displayLive();
    void displayState();
    void tick();

    Ui::TaskTrajectoryDisplay* ui;
    QTimer m_clock;
    QElapsedTimer m_replay;
    std::optional<qint64> m_lastSample;
    Mode m_mode = Mode::Live;
    DeviceData::LeoViewData m_live;
    QMap<qint64, DeviceData::StagePointing> m_samples;
    DeviceData::LeoViewData m_state;
};
