#pragma once

#include "../data/DeviceData.h"
#include <QFrame>
#include <QVariantAnimation>

class QLabel;

class DirectionIndicator final : public QFrame {
    Q_OBJECT
public:
    explicit DirectionIndicator(QWidget* parent = nullptr);
    void showChange(const QString& source, const QString& status,
                    const DeviceData::StagePointing& previous = {},
                    const DeviceData::StagePointing& current = {});

protected:
    void paintEvent(QPaintEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    QVariantAnimation m_motion;
    int m_horizontal = 0;
    int m_vertical = 0;
    QLabel *m_source, *m_stage, *m_azimuth, *m_elevation, *m_turn, *m_tilt;
};
