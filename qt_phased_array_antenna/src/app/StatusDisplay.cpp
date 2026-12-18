#include "StatusDisplay.h"
#include <QDateTime>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QThread>
#include <QVariant>
#include <algorithm>
#include <cmath>
#include <type_traits>

using namespace DeviceData;
namespace {
// Build one index per group update instead of recursively searching the widget tree
// for every cell. The index never outlives the page or the current GUI call.
using Controls = QHash<QString, QWidget*>;
Controls indexControls(QWidget* page) {
    Q_ASSERT(page && QThread::currentThread() == page->thread());
    Controls controls;
    const auto widgets = page->findChildren<QWidget*>();
    controls.reserve(widgets.size());
    for (auto* widget : widgets) {
        if (!widget->objectName().isEmpty()) controls.insert(widget->objectName(), widget);
    }
    return controls;
}

template<class T> T* control(const Controls& root, const QString& name) {
    auto* widget = qobject_cast<T*>(root.value(name));
    Q_ASSERT_X(widget, "StatusDisplay", qPrintable(name));
    return widget;
}
void text(const Controls& root, const QString& name, const QString& value, bool available) {
    if (auto* edit = control<QLineEdit>(root, name)) {
        if (!edit->isReadOnly()) edit->setReadOnly(true);
        if (edit->text() != value) edit->setText(value);
        if (edit->property("dataAvailable") != QVariant(available))
            edit->setProperty("dataAvailable", available);
    }
}
template<class T> void number(const Controls& root, const QString& name, const Value<T>& value, int decimals = -1) {
    QString valueText = QStringLiteral("--");
    bool available = value.has_value();
    if (available) {
        if constexpr (std::is_floating_point<T>::value) {
            available = std::isfinite(*value);
            if (available) valueText = decimals >= 0
                ? QString::number(*value, 'f', decimals)
                : QString::number(*value, 'g', std::is_same<T, float>::value ? 7 : 15);
        } else if constexpr (std::is_signed<T>::value) {
            valueText = QString::number(static_cast<qlonglong>(*value));
        } else {
            valueText = QString::number(static_cast<qulonglong>(*value));
        }
    }
    text(root, name, valueText, available);
}
template<class T> void code(const Controls& root, const QString& name, const Value<T>& value) {
    const QString hex = value ? QStringLiteral("0x%1").arg(static_cast<qulonglong>(*value),
        int(sizeof(T) * 2), 16, QLatin1Char('0')).toUpper() : QStringLiteral("--");
    text(root, name, hex, value.has_value());
}
void led(const Controls& root, const QString& name, const QString& color, const QString& tip,
         Value<std::uint8_t> value, bool active = false, const QString& caption = {}) {
    if (auto* label = control<QLabel>(root, name)) {
        const QVariant code = value ? QVariant(int(*value)) : QVariant();
        // Each indicator has a fixed role. The raw code determines all its visual state.
        if (label->property("dataAvailable").isValid() && label->property("statusCode") == code) return;
        label->setText(caption);
        if (!caption.isEmpty()) label->setAlignment(Qt::AlignCenter);
        const auto style = QStringLiteral("color:white;background-color:%1;border:1px solid #777;border-radius:%2px;")
            .arg(color).arg(label->minimumWidth() / 2);
        if (label->styleSheet() != style) label->setStyleSheet(style);
        const auto description = value ? tip : QStringLiteral("暂无数据");
        label->setToolTip(description);
        label->setAccessibleDescription(description);
        label->setProperty("dataAvailable", value.has_value());
        label->setProperty("statusCode", code);
        label->setProperty("active", active);
    }
}
void rawLed(const Controls& root, const QString& name, const Value<std::uint8_t>& value) {
    // UI protocol v0.1 device/matrix/work state: 0 idle, 1 normal, 2 abnormal.
    const auto color=value && *value==1 ? QStringLiteral("#00B400")
        : value && *value==2 ? QStringLiteral("#DC0000") : QStringLiteral("#9E9E9E");
    const QString caption = !value ? QString() : *value == 0 ? QStringLiteral("空闲")
        : *value == 1 ? QStringLiteral("正常") : *value == 2 ? QStringLiteral("异常") : QStringLiteral("未知");
    const auto tip = value ? QStringLiteral("%1 (0x%2)").arg(caption).arg(*value, 2, 16, QLatin1Char('0'))
                           : QString();
    led(root, name, color, tip, value, value && *value == 1);
}
void completion(const Controls& root, const QString& lightName, const QString& textName,
                const Value<std::uint8_t>& value) {
    const bool known = value && (*value == 0 || *value == 1);
    const QString caption = !value ? QStringLiteral("--") : !known
        ? QStringLiteral("0x%1").arg(*value, 2, 16, QLatin1Char('0')).toUpper()
        : *value == 1 ? QStringLiteral("完成") : QStringLiteral("未完成");
    auto* label = control<QLabel>(root, textName);
    if (label) { label->setText(caption); label->setProperty("dataAvailable", value.has_value()); }
    led(root, lightName, known ? (*value == 1 ? QStringLiteral("#00B400") : QStringLiteral("#DC0000"))
        : QStringLiteral("#9E9E9E"), caption, value, known && *value == 1);
}
void settingResult(const Controls& root, const QString& unset, const QString& success, const QString& fail,
                   const Value<std::uint8_t>& value) {
    const QString names[] = {unset, success, fail};
    const QString colors[] = {QStringLiteral("#D6A600"), QStringLiteral("#00B400"), QStringLiteral("#DC0000")};
    for (int i = 0; i < 3; ++i) {
        const bool active = value && *value == i;
        led(root, names[i], active ? colors[i] : QStringLiteral("#9E9E9E"),
            value && *value <= 2 ? QStringLiteral("设置结果 %1").arg(*value)
            : QString(), value, active);
    }
}
void radioPair(const Controls& root, const QString& zeroName, const QString& oneName,
               const Value<std::uint8_t>& value) {
    auto* zero = control<QRadioButton>(root, zeroName);
    auto* one = control<QRadioButton>(root, oneName);
    if (!zero || !one) return;
    const QSignalBlocker blockZero(zero), blockOne(one);
    const bool exZero = zero->autoExclusive(), exOne = one->autoExclusive();
    zero->setAutoExclusive(false); one->setAutoExclusive(false);
    zero->setChecked(value && *value == 0); one->setChecked(value && *value == 1);
    zero->setAutoExclusive(exZero); one->setAutoExclusive(exOne);
    const QString tip = value && *value > 1
        ? QStringLiteral("0x%1").arg(*value, 2, 16, QLatin1Char('0')) : QString();
    zero->setToolTip(tip); one->setToolTip(tip);
}
QString beijing(const Value<std::int64_t>& value) {
    if (!value) return QStringLiteral("--");
    const auto time = QDateTime::fromMSecsSinceEpoch(*value, Qt::UTC).toOffsetFromUtc(8 * 3600);
    return time.isValid() ? time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")) : QStringLiteral("--");
}
void beijingText(const Controls& root, const QString& name, const Value<std::int64_t>& value) {
    const QString rendered = beijing(value);
    text(root, name, rendered, rendered != QStringLiteral("--"));
}
}

void StatusDisplay::power(QWidget* page, const PowerStatus& state) {
    const auto root = indexControls(page);
    const char* voltage[] = {"antennaModuleVoltage", "vfoModuleVoltage", "mainModuleVoltage",
        "thermalModuleVoltage", "imuModuleVoltage", "trackerModuleVoltage"};
    const char* current[] = {"antennaModuleCurrent", "vfoModuleCurrent", "mainModuleCurrent",
        "thermalModuleCurrent", "imuModuleCurrent", "trackerModuleCurrent"};
    for (std::size_t i = 0; i < PowerChannels; ++i) {
        number(root, QLatin1String(voltage[i]), state.channels[i].voltage_v, 2);
        number(root, QLatin1String(current[i]), state.channels[i].current_a, 2);
    }
    number(root, QStringLiteral("input_w"), state.input_power_w, 0);
    number(root, QStringLiteral("power_temp"), state.temperature_c, 1);
}
void StatusDisplay::navigation(QWidget* page, const NavigationStatus& state) {
    const auto root = indexControls(page);
    const char* angular[] = {"editAngularX", "editAngularY", "editAngularZ"};
    const char* accel[] = {"editAccelX", "editAccelY", "editAccelZ"};
    const char* velocity[] = {"editSpeedNorth", "editSpeedUp", "editSpeedEast"};
    for (int i = 0; i < 3; ++i) {
        number(root, QLatin1String(angular[i]), state.angular_velocity_dps[i], 3);
        number(root, QLatin1String(accel[i]), state.acceleration_mps2[i], 3);
        number(root, QLatin1String(velocity[i]), state.velocity_nue_mps[i], 3);
    }
    completion(root, QStringLiteral("indicatorPositioning"), QStringLiteral("labelStatusIncomplete"), state.position_complete);
    completion(root, QStringLiteral("indicatorOrientation"), QStringLiteral("labelStatusComplete"), state.heading_complete);
    code(root, QStringLiteral("editPositionType"), state.position_type);
    number(root, QStringLiteral("editSatelliteCount"), state.satellite_count);
    number(root, QStringLiteral("editAltitude"), state.altitude_m, 3);
    number(root, QStringLiteral("editLongitude"), state.longitude_deg, 7);
    number(root, QStringLiteral("editLatitude"), state.latitude_deg, 7);
    number(root, QStringLiteral("editRoll"), state.roll_deg, 3);
    number(root, QStringLiteral("editYaw"), state.heading_deg, 3);
    number(root, QStringLiteral("editPitch"), state.pitch_deg, 3);
    number(root, QStringLiteral("editNavTimeMs"), state.navigation_time_ms);
    number(root, QStringLiteral("editUtc"), state.utc_unix_ms);
    beijingText(root, QStringLiteral("editBeijingUtc"), state.utc_unix_ms);
    number(root, QStringLiteral("editWeekMs"), state.week_time_ms);
    number(root, QStringLiteral("editHeave"), state.heave_mm);
    code(root, QStringLiteral("editWorkMode"), state.work_mode);
    code(root, QStringLiteral("editSelfTest"), state.self_test_flags);
    number(root, QStringLiteral("editSystemTemp"), state.temperature_c, 3);
    number(root, QStringLiteral("editPositionAccuracy"), state.position_accuracy_m, 3);
}
void StatusDisplay::antenna(QWidget* page, const AntennaResponseInfo& state) {
    const auto root = indexControls(page);
    // Operation labels exist, but the new inner-data numeric enum has not been agreed.
    code(root, QStringLiteral("ante_recv_type"), state.operation_kind);
}
void StatusDisplay::wave(QWidget* page, const WaveControlStatus& state) {
    const auto root = indexControls(page);
    settingResult(root, QStringLiteral("indicatorStatusUnsetMain"), QStringLiteral("indicatorStatusSuccessMain"),
        QStringLiteral("indicatorStatusFailMain"), state.beam_setting_result);
    rawLed(root, QStringLiteral("indicatorWaveControlState"), state.wave_control_health);
    settingResult(root, QStringLiteral("indicatorSubUnset"), QStringLiteral("indicatorSubSuccess"),
        QStringLiteral("indicatorSubFail"), state.subarray_setting_result);
    for (std::size_t i = 0; i < Beams; ++i) {
        const int n = int(i + 1);
        number(root, QStringLiteral("leFeedbackAzimuth%1").arg(n), state.beams[i].azimuth_deg, 3);
        number(root, QStringLiteral("leFeedbackPitch%1").arg(n), state.beams[i].elevation_deg, 3);
        code(root, QStringLiteral("leFeedbackBeamType%1").arg(n), state.beams[i].beam_type);
        number(root, QStringLiteral("leFeedbackFreq%1").arg(n), state.beams[i].frequency);
        rawLed(root, QStringLiteral("indicatorFeedbackStatus%1").arg(n), state.beams[i].state);
        for (std::size_t sub = 0; sub < RxSubarrays; ++sub)
            rawLed(root, QStringLiteral("indicatorRx%1Beam%2").arg(sub + 1).arg(n), state.rx_state[sub][i]);
        for (std::size_t sub = 0; sub < TxSubarrays; ++sub)
            rawLed(root, QStringLiteral("indicatorTx%1Beam%2").arg(sub + 1).arg(n), state.tx_state[sub][i]);
    }
    number(root, QStringLiteral("leDisplaySubArray"), state.max_subarray_power);
    number(root, QStringLiteral("leDisplaySubArrayNo"), state.max_power_subarray_id);
    number(root, QStringLiteral("leMaxTemperature"), state.max_temperature);
    number(root, QStringLiteral("leFaultSubArray"), state.max_temperature_subarray);
    number(root, QStringLiteral("leArrayNumber"), state.array_number);
    code(root, QStringLiteral("leWaveControlStatus"), state.wave_control_status_code);
    code(root, QStringLiteral("leFaultType"), state.fault_type);
    number(root, QStringLiteral("leFaultSubArray2"), state.fault_subarray_id);
}
void StatusDisplay::highOrbit(QWidget* page, const HighOrbitStatus& state) {
    const auto root = indexControls(page);
    for (std::size_t i = 0; i < Beams; ++i) {
        const int n = int(i + 1);
        number(root, QStringLiteral("leChannel%1UpFreq").arg(n), state.if_channels[i].up_frequency_hz);
        number(root, QStringLiteral("leChannel%1DownFreq").arg(n), state.if_channels[i].down_frequency_hz);
        rawLed(root, QStringLiteral("ledChannel%1Status").arg(n), state.if_channels[i].state);
        const auto& rx = state.rx_beams[i]; const auto& tx = state.tx_beams[i];
        rawLed(root, QStringLiteral("ledRxBeam%1Power").arg(n), rx.power_state);
        rawLed(root, QStringLiteral("ledRxBeam%1Converter").arg(n), rx.converter_state);
        rawLed(root, QStringLiteral("ledRxBeam%1Receiver").arg(n), rx.receiver_state);
        rawLed(root, QStringLiteral("ledRxBeam%1WorkStatus").arg(n), rx.work_state);
        code(root, QStringLiteral("leRxBeam%1WorkMode").arg(n), rx.work_mode);
        number(root, QStringLiteral("leRxBeam%1Azimuth").arg(n), rx.azimuth_deg, 3);
        number(root, QStringLiteral("leRxBeam%1OffAxis").arg(n), rx.off_axis_deg, 3);
        rawLed(root, QStringLiteral("ledTxBeam%1Power").arg(n), tx.power_state);
        rawLed(root, QStringLiteral("ledTxBeam%1Converter").arg(n), tx.converter_state);
        rawLed(root, QStringLiteral("ledTxBeam%1WorkStatus").arg(n), tx.work_state);
        code(root, QStringLiteral("leTxBeam%1WorkMode").arg(n), tx.work_mode);
        number(root, QStringLiteral("leTxBeam%1Azimuth").arg(n), tx.azimuth_deg, 3);
        number(root, QStringLiteral("leTxBeam%1OffAxis").arg(n), tx.off_axis_deg, 3);
    }
    const auto& t = state.terminal;
    number(root, QStringLiteral("leTerminalRoll"), t.roll_deg, 3);
    number(root, QStringLiteral("leTerminalHeading"), t.heading_deg, 3);
    number(root, QStringLiteral("leTerminalPitch"), t.pitch_deg, 3);
    number(root, QStringLiteral("leTerminalHeight"), t.altitude_m, 3);
    number(root, QStringLiteral("leTerminalLongitude"), t.longitude_deg, 7);
    number(root, QStringLiteral("leTerminalLatitude"), t.latitude_deg, 7);
}
void StatusDisplay::highOrbitCalculated(QWidget* page, const HighOrbitCalculated& state) {
    const auto root = indexControls(page);
    number(root, QStringLiteral("leTheoryAzimuth"), state.theoretical_azimuth_deg, 3);
    number(root, QStringLiteral("leTheoryPitch"), state.theoretical_elevation_deg, 3);
    number(root, QStringLiteral("leConvertedAzimuth"), state.converted_azimuth_deg, 3);
    number(root, QStringLiteral("leConvertedOffAxis"), state.converted_off_axis_deg, 3);
}
void StatusDisplay::signalReceiver(QWidget* page, const SignalReceiverReadback& state) {
    const auto root = indexControls(page);
    radioPair(root, QStringLiteral("rb_work_detect"), QStringLiteral("rb_work_beacon"), state.work_mode);
    radioPair(root, QStringLiteral("rb_voltage_off"), QStringLiteral("rb_voltage_on"), state.voltage_mapping_enabled);
    number(root, QStringLiteral("le_report_query_period"), state.report_period);
    number(root, QStringLiteral("le_beacon_query_freq"), state.beacon.frequency);
    number(root, QStringLiteral("le_beacon_query_capture_range"), state.beacon.capture_range);
    number(root, QStringLiteral("le_beacon_query_refresh_period"), state.beacon.refresh_period);
    number(root, QStringLiteral("le_detect_query_carrier_freq"), state.detect.carrier_frequency);
    number(root, QStringLiteral("le_detect_query_symbol_rate"), state.detect.symbol_rate);
    number(root, QStringLiteral("le_detect_query_search_range"), state.detect.search_range);
    number(root, QStringLiteral("le_detect_query_rolloff"), state.detect.rolloff);
    number(root, QStringLiteral("le_detect_query_refresh_period"), state.detect.refresh_period);
}
namespace {
// Summarize only reported states. A fault wins; an unrecognized code is never shown as healthy.
struct ReportedStatus {
    Value<std::uint8_t> code;
    void add(Value<std::uint8_t> next) {
        if (!next || code == 2) return;
        if (!code || *next == 2 || *next > *code) code = next;
    }
};

void summaryLight(const Controls& root, const char* name, const QString& source, Value<std::uint8_t> value = {}) {
    const QString colors[] = {QStringLiteral("#64748b"), QStringLiteral("#11774e"), QStringLiteral("#bd3232")};
    const QString captions[] = {QStringLiteral("未运行"), QStringLiteral("正常"), QStringLiteral("异常")};
    const bool known = value && *value <= 2;
    const auto caption = known ? captions[*value] : value ? QStringLiteral("未知") : QStringLiteral("--");
    const auto detail = value && !known ? QStringLiteral("0x%1").arg(*value, 2, 16, QLatin1Char('0')) : caption;
    led(root, QLatin1String(name), known ? colors[*value] : colors[0], source + QStringLiteral(" · ") + detail,
        value, value == 1, caption);
}

QString reading(const Value<float>& value, int decimals, const QString& unit) {
    if (!value || !std::isfinite(*value)) return QStringLiteral("--");
    return QString::number(*value, 'f', decimals) + unit;
}
}

void StatusDisplay::homeLeo(QWidget* page, const StagePointing& pointing) {
    auto* label = page->findChild<QLabel*>("summaryLeo");
    label->setText(QStringLiteral("低轨方位 %1   俯仰 %2")
                       .arg(reading(pointing.azimuth_deg, 3, QStringLiteral("°")),
                            reading(pointing.elevation_deg, 3, QStringLiteral("°"))));
}

void StatusDisplay::home(QWidget* page, const DisplaySnapshot& s) {
    // A page reset carries an empty group. Do not overwrite any unrelated group's last readback.
    if (!s.navigation && !s.high_orbit && !s.wave && !s.power && !s.antenna && !s.signal_receiver) return;
    const auto root = indexControls(page);
    summaryLight(root, "wholeMachineStatus", {});
    summaryLight(root, "mainControlStatus", {});
    if (s.navigation) {
        const auto& n = *s.navigation;
        completion(root, QStringLiteral("positioningStatusLight"), QStringLiteral("positioningStatusText"), n.position_complete);
        completion(root, QStringLiteral("orientationStatusLight"), QStringLiteral("orientationStatusText"), n.heading_complete);
        code(root, QStringLiteral("typeEdit"), n.position_type);
        number(root, QStringLiteral("satelliteCountEdit"), n.satellite_count);
        number(root, QStringLiteral("rollEdit"), n.roll_deg, 3);
        number(root, QStringLiteral("headingEdit"), n.heading_deg, 3);
        number(root, QStringLiteral("pitchEdit"), n.pitch_deg, 3);
        number(root, QStringLiteral("altitudeEdit"), n.altitude_m, 3);
        number(root, QStringLiteral("longitudeEdit"), n.longitude_deg, 7);
        number(root, QStringLiteral("latitudeEdit"), n.latitude_deg, 7);
    }
    if (s.power) {
        control<QLabel>(root, "summaryPower")->setText(
            QStringLiteral("输入功率 %1   电源温度 %2")
                .arg(reading(s.power->input_power_w, 0, QStringLiteral(" W")),
                     reading(s.power->temperature_c, 1, QStringLiteral(" ℃"))));
    }
    if (s.antenna) {
        const auto op = s.antenna->operation_kind;
        control<QLabel>(root, "summaryAntenna")->setText(QStringLiteral("天线最近操作 %1").arg(
            op ? QStringLiteral("0x%1").arg(*op, 2, 16, QLatin1Char('0')).toUpper() : QStringLiteral("--")));
    }
    if (s.signal_receiver) {
        const auto period = s.signal_receiver->report_period;
        control<QLabel>(root, "summaryReceiver")->setText(QStringLiteral("接收机上报周期 %1").arg(
            period ? QString::number(*period) + " ms" : QStringLiteral("--")));
    }
    if (s.wave) {
        ReportedStatus array;
        for (const auto& row : s.wave->rx_state) for (const auto& code : row) array.add(code);
        for (const auto& row : s.wave->tx_state) for (const auto& code : row) array.add(code);
        summaryLight(root, "antennaArrayStatus", QStringLiteral("波控页收发子阵"), array.code);
    }
    if (s.high_orbit) {
        ReportedStatus power, receiver, intermediate;
        for (int i = 0; i < int(Beams); ++i) {
            const auto& channel = s.high_orbit->if_channels[i];
            number(root, QStringLiteral("homeIf%1_1").arg(i + 1), channel.up_frequency_hz);
            number(root, QStringLiteral("homeIf%1_2").arg(i + 1), channel.down_frequency_hz);
            intermediate.add(channel.state);
            power.add(s.high_orbit->rx_beams[i].power_state);
            power.add(s.high_orbit->tx_beams[i].power_state);
            receiver.add(s.high_orbit->rx_beams[i].receiver_state);
        }
        summaryLight(root, "powerStatus", QStringLiteral("高轨收发波束电源"), power.code);
        summaryLight(root, "receiverStatus", QStringLiteral("高轨接收波束接收机"), receiver.code);
        summaryLight(root, "intermediateFreqStatus", QStringLiteral("高轨中频通道"), intermediate.code);
    }
}
void StatusDisplay::leo(QWidget* page, const LeoViewData& state) {
    const auto root = indexControls(page);
    number(root, QStringLiteral("editCountdown"), state.countdown_ms);
    beijingText(root, QStringLiteral("editBeijingTime"), state.current_utc_unix_ms);
    beijingText(root, QStringLiteral("editStartBeijingTime"), state.start_utc_unix_ms);
    beijingText(root, QStringLiteral("editEndBeijingTime"), state.end_utc_unix_ms);
    number(root, QStringLiteral("editTimeInterval"), state.duration_s);
    QString name = QStringLiteral("--");
    if (state.satellite_name_utf8) {
        const auto& bytes = *state.satellite_name_utf8;
        const auto end = std::find(bytes.begin(), bytes.end(), std::uint8_t(0));
        name = QString::fromUtf8(reinterpret_cast<const char*>(bytes.data()), int(end - bytes.begin()));
    }
    text(root, QStringLiteral("editSatelliteName"), name, state.satellite_name_utf8.has_value());
    number(root, QStringLiteral("editPitchRangeMin"), state.elevation_range_deg[0], 3);
    number(root, QStringLiteral("editPitchRangeMax"), state.elevation_range_deg[1], 3);
    number(root, QStringLiteral("editAzimuthRangeMin"), state.azimuth_range_deg[0], 3);
    number(root, QStringLiteral("editAzimuthRangeMax"), state.azimuth_range_deg[1], 3);
    const char* elevation[] = {"editStartPitch", "editProcessPitch", "editEndPitch"};
    const char* azimuth[] = {"editStartAzimuth", "editProcessAzimuth", "editEndAzimuth"};
    for (int i = 0; i < 3; ++i) {
        number(root, QLatin1String(elevation[i]), state.stage_pointing[i].elevation_deg, 3);
        number(root, QLatin1String(azimuth[i]), state.stage_pointing[i].azimuth_deg, 3);
    }
}
