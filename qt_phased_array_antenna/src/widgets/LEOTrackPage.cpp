#include "CommunicationBar.h"
#include "LEOTrackPage.h"
#include "StatusDisplay.h"
#include "ui_LEOTrack.h"
#include <QDateTime>
#include <QFileDialog>
#include <QFile>
#include <QMessageBox>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <iterator>

namespace {
constexpr int BeijingOffset = 8 * 3600;
QString sampleTime(qint64 ms) {
    return QDateTime::fromMSecsSinceEpoch(ms, Qt::OffsetFromUTC, BeijingOffset).toString(QStringLiteral("HH:mm:ss"));
}
}

LEOTrackPage::LEOTrackPage(QWidget* parent) : QWidget(parent), ui(new Ui::TaskTrajectoryDisplay) {
    ui->setupUi(this);
    new CommunicationBar(this, 2);
    m_clock.setSingleShot(true);
    m_clock.setTimerType(Qt::PreciseTimer);
    connect(&m_clock, &QTimer::timeout, this, &LEOTrackPage::tick);
    on_btnRealtime_clicked();
}

LEOTrackPage::~LEOTrackPage() {
    delete ui;
}

void LEOTrackPage::on_btnBrowseFile_clicked() {
    const QString filePath = QFileDialog::getOpenFileName(this, QStringLiteral("选择星历文件"), QString(),
                                                          QStringLiteral("星历文件 (*.eph)"));
    if (filePath.isEmpty()) return;
    if (!filePath.endsWith(QStringLiteral(".eph"), Qt::CaseInsensitive)) {
        QMessageBox::warning(this, QStringLiteral("警告"), QStringLiteral("仅支持 .eph 文件"));
        return;
    }
    loadEphFile(filePath);
}

void LEOTrackPage::on_btnClearFile_clicked() {
    ui->editFilePath->clear();
    ui->textBrowserRecvSource->clear();
    m_samples.clear();
    on_btnRealtime_clicked();
}

void LEOTrackPage::setMode(Mode mode) {
    m_mode = mode;
    m_clock.stop();
    m_lastSample.reset();
    const bool replay = mode == Mode::Replay;
    if (replay) m_replay.start();
    else m_replay.invalidate();
    ui->labelBeijingTime->setText(replay ? QStringLiteral("回放时间") : QStringLiteral("北京时间"));
    ui->labelCountdown->setText(replay ? QStringLiteral("回放剩余 (ms)") : QStringLiteral("倒计时 (ms)"));
    ui->btnRealtime->setText(replay ? QStringLiteral("返回实时") : QStringLiteral("实时"));
    ui->btnReplay->setText(replay ? QStringLiteral("重新回放") : QStringLiteral("星历回放"));
    ui->btnReplay->setEnabled(m_samples.size() >= 2);
}

void LEOTrackPage::on_btnRealtime_clicked() {
    setMode(Mode::Live);
    m_state = {};
    displayLive();
}

void LEOTrackPage::on_btnReplay_clicked() {
    if (m_samples.size() < 2) return;
    showEphemeris(Mode::Replay);
}

void LEOTrackPage::tick() {
    if (m_mode == Mode::Live) {
        // Keep Beijing time ticking while waiting for a timestamp from the device.
        const auto now = QDateTime::currentMSecsSinceEpoch();
        ui->editBeijingTime->setText(QDateTime::fromMSecsSinceEpoch(now, Qt::OffsetFromUTC, BeijingOffset)
                                         .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")));
        m_clock.start(int(1000 - now % 1000));
        return;
    }
    // Reconstruct the file time from elapsed time, so a delayed event never slows the track.
    const bool replay = m_replay.isValid();
    const auto now = replay ? std::min(m_samples.firstKey() + m_replay.elapsed(), m_samples.lastKey())
                            : QDateTime::currentMSecsSinceEpoch();
    refreshAt(now);
    if (replay && now == m_samples.lastKey()) return;
    m_clock.start(int(1000 - now % 1000));
}

void LEOTrackPage::refreshAt(qint64 utcMs) {
    if (m_mode == Mode::Live) return;
    m_state.current_utc_unix_ms = utcMs;
    auto& current = m_state.stage_pointing[1];
    DeviceData::StagePointing previous;
    std::optional<qint64> sample;
    const bool replay = m_replay.isValid();
    QString hint = QStringLiteral("本地星历 · 按北京时间更新");
    QString status = QStringLiteral("等待加载星历");
    if (!m_samples.isEmpty()) {
        current = {};
        m_state.countdown_ms = (replay ? m_samples.lastKey() : m_samples.firstKey()) - utcMs;
        if (replay) hint = utcMs == m_samples.lastKey() ? QStringLiteral("回放结束，已停在末条记录")
                                                       : QStringLiteral("正在按星历原速回放");
        // Files are second-resolution. Keep the final sample for its entire second.
        if (utcMs < m_samples.firstKey()) {
            status = QStringLiteral("等待开始");
        } else if (utcMs >= m_samples.lastKey() + 1000) {
            status = QStringLiteral("星历已结束");
            if (m_samples.size() >= 2) hint = QStringLiteral("已过星历时段，点击“星历回放”查看");
        } else {
            const auto it = std::prev(m_samples.upperBound(utcMs));
            sample = it.key();
            current = it.value();
            status = sampleTime(it.key()) + QStringLiteral("  首条记录");
            if (it != m_samples.cbegin()) {
                const auto prior = std::prev(it);
                previous = prior.value();
                status = sampleTime(prior.key()) + QStringLiteral(" → ") + sampleTime(it.key());
            }
        }
    }
    displayState();
    ui->labelLeoMode->setText(hint);
    if (!sample || sample != m_lastSample)
        ui->directionDiagramArea->showChange(replay ? QStringLiteral("星历回放 · 1×") : QStringLiteral("星历指向"),
                                             status, previous, current);
    m_lastSample = sample;
}

void LEOTrackPage::displayState() {
    StatusDisplay::leo(this, m_state);
    emit pointingChanged(m_state.stage_pointing[1]);
}

void LEOTrackPage::applySnapshot(const DeviceData::LeoViewData& state) {
    // Keep receiving during file viewing. A disconnect clears only the cached live state.
    m_live = state;
    if (m_mode == Mode::Live) displayLive();
}

void LEOTrackPage::displayLive() {
    const auto& state = m_live;
    const bool samePass = state.start_utc_unix_ms == m_state.start_utc_unix_ms &&
                          state.satellite_name_utf8 == m_state.satellite_name_utf8;
    const bool newer = !state.current_utc_unix_ms || !m_state.current_utc_unix_ms ||
                       *state.current_utc_unix_ms > *m_state.current_utc_unix_ms;
    const auto previous = samePass && newer ? m_state.stage_pointing[1] : DeviceData::StagePointing{};
    m_clock.stop();
    m_state = state;
    displayState();
    if (!state.current_utc_unix_ms) tick();
    ui->labelLeoMode->setText(QStringLiteral("实时 · 下位机数据"));
    const auto& current = state.stage_pointing[1];
    if (!current.azimuth_deg && !current.elevation_deg) {
        ui->labelLeoMode->setText(QStringLiteral("实时 · 等待下位机数据"));
        ui->directionDiagramArea->showChange(QStringLiteral("下位机指向"), QStringLiteral("等待指向数据"));
        return;
    }
    const bool comparable = (previous.azimuth_deg && current.azimuth_deg) ||
                            (previous.elevation_deg && current.elevation_deg);
    ui->directionDiagramArea->showChange(QStringLiteral("下位机指向"),
        comparable ? QStringLiteral("上一条 → 当前") : QStringLiteral("等待下一条记录"), previous, current);
}

bool LEOTrackPage::loadEphFile(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("警告"), QStringLiteral("文件打开失败"));
        return false;
    }
    const auto rawData = file.readAll();
    QString content = QString::fromUtf8(rawData);
    if (content.contains(QChar::ReplacementCharacter)) content = QString::fromLocal8Bit(rawData);

    // Build the new timeline before replacing a previously valid file. For duplicate
    // timestamps the last valid record wins, including in the displayed ranges.
    QMap<qint64, DeviceData::StagePointing> samples;
    const QRegularExpression whitespace(QStringLiteral("\\s+"));
    const auto lines = content.split(QRegularExpression(QStringLiteral("[\\r\\n]+")), Qt::SkipEmptyParts);
    for (const auto& line : lines) {
        const auto parts = line.split(whitespace, Qt::SkipEmptyParts);
        if (parts.size() < 4) continue;
        auto time = QDateTime::fromString(parts[0] + " " + parts[1], QStringLiteral("yyyy.MM.dd HH:mm:ss"));
        time.setOffsetFromUtc(BeijingOffset);
        bool okAz, okPitch;
        const float azimuth = parts[2].toFloat(&okAz);
        const float pitch = parts[3].toFloat(&okPitch);
        if (time.isValid() && okAz && okPitch && std::isfinite(azimuth) && std::isfinite(pitch))
            samples.insert(time.toMSecsSinceEpoch(), {pitch, azimuth});
    }
    if (samples.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("警告"), QStringLiteral("文件中未解析到有效 .eph 数据"));
        return false;
    }

    ui->editFilePath->setText(filePath);
    ui->textBrowserRecvSource->setPlainText(content);
    m_samples.swap(samples);
    showEphemeris(Mode::File);
    return true;
}

void LEOTrackPage::showEphemeris(Mode mode) {
    m_state = {};
    m_state.start_utc_unix_ms = m_samples.firstKey();
    m_state.end_utc_unix_ms = m_samples.lastKey();
    m_state.duration_s = (m_samples.lastKey() - m_samples.firstKey()) / 1000;
    m_state.stage_pointing.front() = m_samples.first();
    if (m_samples.size() > 1) m_state.stage_pointing.back() = m_samples.last();
    auto range = [this](auto axis) {
        const auto bounds = std::minmax_element(m_samples.cbegin(), m_samples.cend(),
            [axis](const auto& a, const auto& b) { return a.*axis < b.*axis; });
        return std::array<DeviceData::Value<float>, 2>{(*bounds.first).*axis, (*bounds.second).*axis};
    };
    m_state.azimuth_range_deg = range(&DeviceData::StagePointing::azimuth_deg);
    m_state.elevation_range_deg = range(&DeviceData::StagePointing::elevation_deg);
    setMode(mode);
    tick();
}
