#include "DirectionIndicator.h"
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <cmath>

namespace {
std::optional<double> difference(std::optional<float> a, std::optional<float> b, bool circular) {
    if (!a || !b || !std::isfinite(*a) || !std::isfinite(*b)) return {};
    // Compare at the same precision as the fields above the indicator.
    double d = std::round(double(*b) * 1000) - std::round(double(*a) * 1000);
    if (circular) d = std::remainder(d, 360000.0);
    return d == 0 ? 0.0 : d / 1000;
}

QString degrees(std::optional<double> value) {
    if (!value) return QStringLiteral("--");
    return (*value > 0 ? QStringLiteral("+") : QString()) + QString::number(*value, 'f', 3) + QChar(0xb0);
}

int direction(std::optional<double> value) {
    return !value || *value == 0 ? 0 : *value > 0 ? 1 : -1;
}
}

DirectionIndicator::DirectionIndicator(QWidget* parent) : QFrame(parent), m_motion(this) {
    auto* grid = new QGridLayout(this);
    grid->setContentsMargins(12, 8, 12, 8);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(0);
    // Leave the middle third free for the six arrows.
    for (int col : {0, 2, 4, 8}) grid->setColumnStretch(col, 1);
    grid->setColumnStretch(3, 2);
    grid->setColumnMinimumWidth(3, 220);
    auto label = [this, grid](const char* name, int row, int col, const QString& text = {}) {
        auto* item = new QLabel(text, this);
        item->setObjectName(QLatin1String(name));
        grid->addWidget(item, row, col);
        return item;
    };
    m_source = label("directionSource", 0, 1);
    m_stage = label("directionStage", 1, 1);
    m_stage->setMinimumWidth(fontMetrics().horizontalAdvance(QStringLiteral("00:00:00 → 00:00:00   ")));
    label("azimuthLabel", 0, 5, QStringLiteral("方位变化"));
    label("elevationLabel", 1, 5, QStringLiteral("俯仰变化"));
    m_azimuth = label("azimuthDelta", 0, 6);
    m_elevation = label("elevationDelta", 1, 6);
    m_turn = label("turnDirection", 0, 7);
    m_tilt = label("tiltDirection", 1, 7);
    m_turn->setMinimumWidth(fontMetrics().horizontalAdvance(QStringLiteral("向左 · 逆时针  ")));
    m_azimuth->setMinimumWidth(fontMetrics().horizontalAdvance(QStringLiteral("+180.000°  ")));
    setToolTip(QStringLiteral("比较相邻两条指向记录。方位取最短转角，灰色箭头表示该方向未激活。"));
    m_motion.setDuration(750);
    m_motion.setStartValue(0.0);
    m_motion.setEndValue(1.0);
    connect(&m_motion, &QVariantAnimation::valueChanged, this, [this] {
        update(width() / 2 - 110, height() / 2 - 44, 220, 88);
    });
    showChange(QStringLiteral("星历指向"), QStringLiteral("等待加载星历"));
}

void DirectionIndicator::showChange(const QString& source, const QString& status,
                                    const DeviceData::StagePointing& previous,
                                    const DeviceData::StagePointing& current) {
    m_source->setText(source);
    m_stage->setText(status);
    const auto azimuth = difference(previous.azimuth_deg, current.azimuth_deg, true);
    const auto elevation = difference(previous.elevation_deg, current.elevation_deg, false);
    const bool ambiguous = azimuth && std::abs(*azimuth) == 180.0;
    m_horizontal = ambiguous ? 0 : direction(azimuth);
    m_vertical = direction(elevation);
    m_azimuth->setText(ambiguous ? QStringLiteral("180.000°") : degrees(azimuth));
    m_elevation->setText(degrees(elevation));
    m_turn->setText(!azimuth ? QString() : ambiguous ? QStringLiteral("方向未定")
        : m_horizontal > 0 ? QStringLiteral("向右 · 顺时针")
        : m_horizontal < 0 ? QStringLiteral("向左 · 逆时针") : QStringLiteral("保持"));
    m_tilt->setText(!elevation ? QString() : m_vertical > 0 ? QStringLiteral("向上")
        : m_vertical < 0 ? QStringLiteral("向下") : QStringLiteral("保持"));
    // Only a new, non-zero change can trigger motion. Never run a free-standing loop.
    if (!m_horizontal && !m_vertical) m_motion.stop();
    else if (isVisible() && m_motion.state() != QAbstractAnimation::Running) m_motion.start();
    update();
}

void DirectionIndicator::hideEvent(QHideEvent* event) {
    m_motion.stop();
    QFrame::hideEvent(event);
}

void DirectionIndicator::paintEvent(QPaintEvent* event) {
    QFrame::paintEvent(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(width() / 2, height() / 2);
    const QColor active(0x10, 0x73, 0xbf), idle(0xa0, 0xb5, 0xc9);
    const double progress = m_motion.state() == QAbstractAnimation::Running ? m_motion.currentValue().toDouble() : 1;
    const auto arrowPen = [&](bool on) {
        p.setPen(QPen(on ? active : idle, on ? 2.8 : 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    };
    for (int side : {-1, 1}) {
        for (bool vertical : {false, true}) {
            const bool on = (vertical ? m_vertical : m_horizontal) == side;
            p.save();
            p.rotate(vertical ? -90 * side : side == 1 ? 0 : 180);
            arrowPen(on);
            const double tip = (vertical ? 35 : 48) - (on ? (1 - progress) * (vertical ? 14 : 22) : 0);
            p.drawLine(QPointF(13, 0), QPointF(tip, 0));
            p.drawLine(QPointF(tip - 6, -6), QPointF(tip, 0));
            p.drawLine(QPointF(tip - 6, 6), QPointF(tip, 0));
            p.restore();
        }

        p.save();
        p.scale(side, 1);
        p.translate(84, 0);
        const bool on = m_horizontal == side;
        arrowPen(on);
        p.rotate(-40 + (on ? 360 * progress : 0));
        p.drawArc(-13, -13, 26, 26, 0, 275 * 16);
        p.drawLine(8, -5, 13, 1);
        p.drawLine(18, -4, 13, 1);
        p.restore();
    }
    const auto center = m_horizontal || m_vertical ? active : idle;
    p.setPen(QPen(center, 1.5));
    p.drawEllipse(QPoint(), 7, 7);
    p.setBrush(center);
    p.drawEllipse(QPoint(), 2, 2);
}
