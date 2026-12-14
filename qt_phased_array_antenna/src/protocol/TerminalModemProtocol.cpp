#include "TerminalModemProtocol.h"
#include <QtEndian>
#include <QSet>

namespace {
constexpr int MaxFrameLength = 256; // complete unescaped frame, including flags
constexpr int MaxEscapedInterior = (MaxFrameLength - 2) * 2;
quint8 byte(const QByteArray& data, int offset) { return quint8(data.at(offset)); }
template<class T> T number(const QByteArray& data, int offset = 0) {
    return qFromBigEndian<T>(reinterpret_cast<const uchar*>(data.constData() + offset));
}
bool isSet(quint8 command) {
    return command == 0x80 || command == 0x90 || command == 0xA0 ||
        command == 0xB0 || command == 0xC0;
}
}

const TerminalModemProtocol::key_word_map_frame_func TerminalModemProtocol::gkwmff_read[] = {
    {0x01,12,"star_cutting", &TerminalModemProtocol::star_cutting_instruct_info_analysis},
    {0x02,4,"send_frequency_mhz", &TerminalModemProtocol::scalar_info_analysis},
    {0x03,4,"send_bwp_frequency_mhz", &TerminalModemProtocol::scalar_info_analysis},
    {0x04,4,"recv_frequency_mhz", &TerminalModemProtocol::scalar_info_analysis},
    {0x05,4,"recv_bwp_frequency_mhz", &TerminalModemProtocol::scalar_info_analysis},
    {0x06,2,"buc_attenuation_db", &TerminalModemProtocol::scalar_info_analysis},
    {0x07,2,"bdc_attenuation_db", &TerminalModemProtocol::scalar_info_analysis},
    {0x08,1,"antenna_switch_raw", &TerminalModemProtocol::scalar_info_analysis},
    {0x0A,2,"phased_array_status_raw", &TerminalModemProtocol::scalar_info_analysis},
    {0x0B,1,"antenna_type_raw", &TerminalModemProtocol::scalar_info_analysis},
    {0x0D,4,"beam_pointing", &TerminalModemProtocol::antenna_beam_point_angle_info_analysis},
    {0x11,1,"send_polarization", &TerminalModemProtocol::scalar_info_analysis},
    {0x12,1,"recv_polarization", &TerminalModemProtocol::scalar_info_analysis},
    {0x14,2,"temperature_raw", &TerminalModemProtocol::scalar_info_analysis},
    {0x46,5,"antenna_ability", &TerminalModemProtocol::antenna_ability_info_analysis},
    {0x47,1,"send_channel_gain_db", &TerminalModemProtocol::scalar_info_analysis},
    {0x48,1,"buc_attenuation_range_raw", &TerminalModemProtocol::scalar_info_analysis},
    {0x49,1,"recv_channel_gain_db", &TerminalModemProtocol::scalar_info_analysis},
    {0x4A,1,"bdc_attenuation_range_raw", &TerminalModemProtocol::scalar_info_analysis}
};
const TerminalModemProtocol::key_word_map_frame_func TerminalModemProtocol::gkwmff_factory[] = {
    {0x6E,-1,"device_name", &TerminalModemProtocol::scalar_info_analysis},
    {0x6F,-1,"manufacturer", &TerminalModemProtocol::scalar_info_analysis},
    {0x70,-1,"serial_number", &TerminalModemProtocol::scalar_info_analysis},
    {0x71,-1,"manufacture_date", &TerminalModemProtocol::scalar_info_analysis},
    {0x72,-1,"software_version", &TerminalModemProtocol::scalar_info_analysis}
};
const TerminalModemProtocol::key_word_map_frame_func TerminalModemProtocol::gkwmff_app[] = {
    {0x81,1,"self_check_raw", &TerminalModemProtocol::scalar_info_analysis},
    {0x82,50,"tod", &TerminalModemProtocol::tod_info_analysis}
};
const TerminalModemProtocol::order_word_map_func TerminalModemProtocol::gowmf[] = {
    {SetResponse, &TerminalModemProtocol::recv_moderm_info_set_cmd_ack},
    {QueryResponse, &TerminalModemProtocol::control_parameter_read_analysis},
    {Proactive, &TerminalModemProtocol::recv_moderm_info_app_frame},
    {FactoryResponse, &TerminalModemProtocol::recv_moderm_info_factory_info}
};

TerminalModemProtocol::TerminalModemProtocol(QObject* parent) : IProtocol(parent) {
    qRegisterMetaType<TerminalModemProtocol::Frame>("TerminalModemProtocol::Frame");
}
bool TerminalModemProtocol::fail(const QString& error) {
    m_lastError = error;
    emit protocolError(error);
    return false;
}
void TerminalModemProtocol::reset() {
    m_pending.clear(); m_inFrame = false; m_values.clear(); m_results.clear(); m_lastError.clear();
}
quint8 TerminalModemProtocol::moderm_get_check_sum(const QByteArray& data) {
    quint8 result = 0;
    for (char value : data) result = quint8(result + quint8(value));
    return result;
}
QByteArray TerminalModemProtocol::send_frame_escape_process(quint8 command, const QByteArray& body) {
    if (body.size() > MaxFrameLength - 6) { fail(QStringLiteral("frame exceeds 256 bytes")); return {}; }
    const quint16 length = quint16(body.size() + 1); // command + body, excludes checksum
    QByteArray inner;
    inner.append(char(length >> 8)); inner.append(char(length));
    inner.append(char(command)); inner.append(body);
    inner.append(char(moderm_get_check_sum(inner.mid(2))));
    QByteArray frame(1, char(0x7E));
    for (char value : inner) {
        if (quint8(value) == 0x7E) frame.append(QByteArray::fromHex("7d5e"));
        else if (quint8(value) == 0x7D) frame.append(QByteArray::fromHex("7d5d"));
        else frame.append(value);
    }
    frame.append(char(0x7E));
    return frame;
}
bool TerminalModemProtocol::validate_write_body(quint8 command, const QByteArray& body) {
    if (command == Query || command == FactoryQuery)
        return body.isEmpty() || fail(QStringLiteral("query body must be empty"));
    if (command == ProactiveResponse) {
        if (body.isEmpty() || body.size() % 2) return fail(QStringLiteral("invalid proactive result pairs"));
        QSet<quint8> keys;
        for (int i = 0; i < body.size(); i += 2) {
            const quint8 key = byte(body, i);
            if ((key != 0x81 && key != 0x82) || keys.contains(key))
                return fail(QStringLiteral("invalid proactive result"));
            keys.insert(key);
        }
        return true;
    }
    if (!isSet(command)) return fail(QStringLiteral("unsupported outgoing command"));
    if (body.isEmpty()) return fail(QStringLiteral("set command requires parameters"));
    // The source control-write registry only accepts these base keys. The command
    // selects the beam/mode; C0 is a mode, never used as an array index.
    const QSet<quint8> writable{0x01,0x02,0x03,0x04,0x06,0x07,0x08,0x0D,0x11,0x12};
    QSet<quint8> keys;
    for (int i = 0; i < body.size();) {
        if (body.size() - i < 2) return fail(QStringLiteral("truncated parameter header"));
        quint8 key = byte(body, i), length = byte(body, i + 1);
        if (!writable.contains(key) || keys.contains(key)) return fail(QStringLiteral("unsupported or duplicate set key"));
        const key_word_map_frame_func* entry = nullptr;
        for (const auto& item : gkwmff_read) if (item.key_word == key) { entry = &item; break; }
        if (!entry || length != entry->parame_length || body.size() - i - 2 < length)
            return fail(QStringLiteral("invalid set parameter length"));
        keys.insert(key); i += 2 + length;
    }
    return true;
}
QByteArray TerminalModemProtocol::buildCommand(const QByteArray& data, const QVariantMap& para) {
    m_lastError.clear();
    bool ok = false;
    const int command = para.value(QStringLiteral("order_word")).toInt(&ok);
    if (!ok || command < 0 || command > 255) { fail(QStringLiteral("order_word is required (0..255)")); return {}; }
    if (!validate_write_body(quint8(command), data)) return {};
    return send_frame_escape_process(quint8(command), data);
}
QByteArray TerminalModemProtocol::buildSetCommand(quint8 command, const QVector<Parameter>& parameters) {
    QByteArray body;
    for (const auto& parameter : parameters) {
        if (parameter.value.size() > 255) { fail(QStringLiteral("parameter exceeds 255 bytes")); return {}; }
        body.append(char(parameter.key_word)); body.append(char(parameter.value.size())); body.append(parameter.value);
    }
    if (!isSet(command)) { fail(QStringLiteral("not a set command")); return {}; }
    return buildCommand(body, {{QStringLiteral("order_word"), command}});
}
QByteArray TerminalModemProtocol::buildQueryCommand(bool factory) {
    return buildCommand({}, {{QStringLiteral("order_word"), factory ? FactoryQuery : Query}});
}
QByteArray TerminalModemProtocol::buildProactiveResponse(const QMap<quint8, quint8>& results) {
    QByteArray body;
    for (auto it = results.cbegin(); it != results.cend(); ++it) { body.append(char(it.key())); body.append(char(it.value())); }
    return buildCommand(body, {{QStringLiteral("order_word"), ProactiveResponse}});
}
void TerminalModemProtocol::parseResponse(const QByteArray& data) {
    for (char value : data) {
        if (quint8(value) == 0x7E) {
            QByteArray pending;
            pending.swap(m_pending);
            const bool complete = m_inFrame && !pending.isEmpty();
            m_inFrame = true; // supports adjacent flags and a shared end/start flag
            if (complete) recv_moderm_info_analysis(pending);
        } else if (m_inFrame) {
            if (m_pending.size() >= MaxEscapedInterior) {
                m_pending.clear(); m_inFrame = false;
                fail(QStringLiteral("escaped frame exceeds limit"));
            } else m_pending.append(value);
        }
    }
}
void TerminalModemProtocol::parseDatagram(const QByteArray& data) {
    m_pending.clear(); m_inFrame = false;
    parseResponse(data);
    m_pending.clear(); m_inFrame = false;
}
void TerminalModemProtocol::recv_moderm_info_analysis(const QByteArray& escaped) {
    QByteArray inner;
    for (int i = 0; i < escaped.size(); ++i) {
        quint8 value = byte(escaped, i);
        if (value == 0x7D) {
            if (++i == escaped.size() || (byte(escaped, i) != 0x5E && byte(escaped, i) != 0x5D)) {
                fail(QStringLiteral("invalid escape sequence")); return;
            }
            value = byte(escaped, i) ^ 0x20;
        }
        inner.append(char(value));
    }
    if (inner.size() < 4 || inner.size() > MaxFrameLength - 2) { fail(QStringLiteral("invalid frame size")); return; }
    Frame frame;
    frame.frame_length = number<quint16>(inner);
    frame.order_word = byte(inner, 2);
    if (moderm_get_check_sum(inner.mid(2, inner.size() - 3)) != byte(inner, inner.size() - 1)) {
        fail(QStringLiteral("checksum mismatch")); return;
    }
    const int actual = inner.size() - 3;
    const int difference = actual - frame.frame_length;
    if (difference != 0) {
        const bool sourceLength = ((frame.order_word == QueryResponse || frame.order_word == Proactive) && difference == 1)
            || (frame.order_word == FactoryResponse && difference == 10);
        if (m_lengthPolicy != LengthPolicy::SourceCompatible || !sourceLength) { fail(QStringLiteral("frame length mismatch")); return; }
        frame.source_length_compatibility = true;
    }
    bool found = false;
    for (const auto& entry : gowmf) {
        if (entry.order_word != frame.order_word) continue;
        found = true;
        if (!(this->*entry.order_word_func)(frame, inner.mid(3, inner.size() - 4))) return;
        break;
    }
    if (!found) { fail(QStringLiteral("unsupported incoming command")); return; }
    // Compatibility is limited to the source's full five-string factory reply.
    if (frame.source_length_compatibility && frame.order_word == FactoryResponse &&
        (frame.parameters.size() != 5 || frame.values.size() != 5)) {
        fail(QStringLiteral("legacy factory length requires five known fields")); return;
    }
    for (auto it = frame.values.cbegin(); it != frame.values.cend(); ++it) m_values.insert(it.key(), it.value());
    if (frame.order_word == SetResponse) m_results = frame.results;
    m_lastError.clear();
    emit frameReceived(frame);
    // Generation/connection selection and actual writes remain the manager's job.
    if (frame.order_word == Proactive) {
        QMap<quint8, quint8> accepted;
        for (const auto& p : frame.parameters) if (p.key_word == 0x81 || p.key_word == 0x82) accepted.insert(p.key_word, 0x20);
        if (!accepted.isEmpty()) emit responseReady(buildProactiveResponse(accepted));
    }
}
bool TerminalModemProtocol::recv_moderm_info_set_cmd_ack(Frame& frame, const QByteArray& body) {
    if (body.isEmpty() || body.size() % 2) return fail(QStringLiteral("invalid set result pairs"));
    for (int i = 0; i < body.size(); i += 2) {
        const quint8 key = byte(body, i), result = byte(body, i + 1);
        if (frame.results.contains(key)) return fail(QStringLiteral("duplicate result key"));
        frame.results.insert(key, result);
    }
    return true;
}
bool TerminalModemProtocol::control_parameter_read_analysis(Frame& f, const QByteArray& b) {
    return parameter_analysis(f, b, gkwmff_read, int(sizeof(gkwmff_read) / sizeof(gkwmff_read[0])));
}
bool TerminalModemProtocol::recv_moderm_info_factory_info(Frame& f, const QByteArray& b) {
    return parameter_analysis(f, b, gkwmff_factory, int(sizeof(gkwmff_factory) / sizeof(gkwmff_factory[0])));
}
bool TerminalModemProtocol::recv_moderm_info_app_frame(Frame& f, const QByteArray& b) {
    return parameter_analysis(f, b, gkwmff_app, int(sizeof(gkwmff_app) / sizeof(gkwmff_app[0])));
}
bool TerminalModemProtocol::parameter_analysis(Frame& frame, const QByteArray& body, const key_word_map_frame_func* table, int count) {
    if (body.isEmpty()) return fail(QStringLiteral("parameter body is empty"));
    QVector<Parameter> unknown;
    for (int i = 0; i < body.size();) {
        if (body.size() - i < 2) return fail(QStringLiteral("truncated parameter header"));
        const quint8 key = byte(body, i), length = byte(body, i + 1);
        if (body.size() - i - 2 < length) return fail(QStringLiteral("truncated parameter"));
        Parameter p{key, body.mid(i + 2, length)};
        int index = -1, beam = -1;
        for (int j = 0; j < count; ++j) {
            if (table[j].key_word == key) { index = j; break; }
        }
        // Expand only the four explicitly per-beam keywords, within 0..3.
        // 47 is both one-byte channel gain and two-byte beam-2 BDC in the
        // supplied definitions. Their declared lengths disambiguate the key.
        if (frame.order_word == QueryResponse &&
            (index < 0 || table[index].parame_length != length)) {
            int expanded = -1;
            for (int b = 1; b < 4 && expanded < 0; ++b)
                for (int j = 0; j < count; ++j)
                    if ((table[j].key_word == 0x04 || table[j].key_word == 0x07 || table[j].key_word == 0x0D || table[j].key_word == 0x12)
                        && key == table[j].key_word + b * 0x20 && (index < 0 || length == table[j].parame_length)) { expanded = j; beam = b; break; }
            if (expanded >= 0) index = expanded;
        }
        if (index >= 0) {
            const auto& entry = table[index];
            if ((entry.parame_length >= 0 && length != entry.parame_length) || (entry.parame_length == -1 && length > 32))
                return fail(QStringLiteral("known parameter length mismatch"));
            if (frame.order_word == QueryResponse && (key == 0x04 || key == 0x07 || key == 0x0D || key == 0x12)) beam = 0;
            (this->*entry.key_word_func)(frame, p, beam);
        } else unknown.append(p); // skip by declared length; never spin on an unknown key
        frame.parameters.append(p); i += length + 2;
    }
    // No externally visible partial update when a later parameter is malformed.
    // Unknown fields are retained in Frame.parameters as well as this diagnostic.
    for (const auto& p : unknown) emit unknownParameter(frame.order_word, p.key_word, p.value);
    return true;
}
void TerminalModemProtocol::scalar_info_analysis(Frame& frame, const Parameter& p, int beam) {
    const key_word_map_frame_func* table = frame.order_word == FactoryResponse ? gkwmff_factory :
        frame.order_word == Proactive ? gkwmff_app : gkwmff_read;
    quint8 base = beam > 0 ? quint8(p.key_word - beam * 0x20) : p.key_word;
    const key_word_map_frame_func* entry = table;
    while (entry->key_word != base) ++entry; // called only after registry lookup
    QString name = QString::fromLatin1(entry->name);
    if (beam >= 0) name += QStringLiteral("_%1").arg(beam);
    QVariant value;
    if (frame.order_word == FactoryResponse) value = p.value; // encoding not specified
    else if (base == 0x06 || base == 0x07) value = number<quint16>(p.value) / 100.0;
    else if (p.value.size() == 1) value = byte(p.value, 0);
    else if (p.value.size() == 2) value = number<quint16>(p.value);
    else value = number<quint32>(p.value);
    frame.values.insert(name, value);
}
void TerminalModemProtocol::antenna_beam_point_angle_info_analysis(Frame& frame, const Parameter& p, int beam) {
    frame.values.insert(QStringLiteral("azimuth_deg_%1").arg(beam), number<quint16>(p.value) / 100.0);
    frame.values.insert(QStringLiteral("elevation_deg_%1").arg(beam), number<quint16>(p.value, 2) / 100.0);
}
void TerminalModemProtocol::star_cutting_instruct_info_analysis(Frame& frame, const Parameter& p, int) {
    QVariantMap data;
    data.insert("satellite_sn", number<quint16>(p.value)); data.insert("valid_raw", byte(p.value, 2));
    data.insert("gps_week", (quint32(byte(p.value, 3)) << 16) | (quint32(byte(p.value, 4)) << 8) | byte(p.value, 5));
    data.insert("gps_sec", number<quint32>(p.value, 6)); data.insert("gps_msec", number<quint16>(p.value, 10));
    frame.values.insert("star_cutting", data);
}
void TerminalModemProtocol::antenna_ability_info_analysis(Frame& frame, const Parameter& p, int) {
    // Explicit wire order from full_query_parameter_convert_send_struct_ican;
    // differs from the declaration order of struct antenna_ability.
    QVariantMap data;
    data.insert("normal_eirp_dbw", byte(p.value, 0)); data.insert("minimum_eirp_dbw", byte(p.value, 1));
    data.insert("normal_gt_db_k", qint8(byte(p.value, 2)) / 10.0);
    data.insert("minimum_gt_db_k", qint8(byte(p.value, 3)) / 10.0);
    data.insert("minimum_elevation_deg", byte(p.value, 4)); frame.values.insert("antenna_ability", data);
}
void TerminalModemProtocol::tod_info_analysis(Frame& frame, const Parameter& p, int) {
    QVariantMap data;
    data.insert("year", number<quint16>(p.value)); data.insert("month", byte(p.value, 2)); data.insert("day", byte(p.value, 3));
    data.insert("utc_sec_raw", number<qint32>(p.value, 4));
    data.insert("longitude_deg", number<qint32>(p.value, 8) / 1e7);
    data.insert("latitude_deg", number<qint32>(p.value, 12) / 1e7);
    data.insert("altitude_m", number<qint32>(p.value, 16) / 1000.0);
    data.insert("velocity_e_mps", number<qint32>(p.value, 20) / 100.0);
    data.insert("velocity_n_mps", number<qint32>(p.value, 24) / 100.0);
    data.insert("velocity_u_mps", number<qint32>(p.value, 28) / 100.0);
    data.insert("heading_deg", number<quint16>(p.value, 32) / 100.0);
    data.insert("pitch_deg", number<qint16>(p.value, 34) / 100.0);
    data.insert("roll_deg", number<qint16>(p.value, 36) / 100.0);
    data.insert("x_gyro_dps", number<qint32>(p.value, 38) / 1e5);
    data.insert("y_gyro_dps", number<qint32>(p.value, 42) / 1e5);
    data.insert("z_gyro_dps", number<qint32>(p.value, 46) / 1e5);
    frame.values.insert("tod", data);
}
