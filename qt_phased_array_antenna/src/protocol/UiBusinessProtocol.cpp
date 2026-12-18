#include "UiBusinessProtocol.h"
#include <QtEndian>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <type_traits>

using namespace DeviceData;
namespace {
quint8 byte(const QByteArray& b, int i) {
    return quint8(b.at(i));
}
quint16 u16(const QByteArray& b, int i) {
    return (quint16(byte(b, i)) << 8) | byte(b, i + 1);
}
void put(QByteArray& b, quint64 value, int size) {
    for (int i = size - 1; i >= 0; --i) b.append(char(value >> (8 * i)));
}
quint8 sum(const QByteArray& b) {
    quint8 value = 0;
    for (char c : b) value += quint8(c);
    return value;
}
enum Type
{
    U8,
    U16,
    U32,
    U64,
    F32,
    F64,
    Text
};
struct Field {
    const char* name;
    Type type;
};
struct Operation {
    quint8 page, key;
    std::initializer_list<Field> fields;
    int returnSize;
};
// Registration and parameter dispatch follow the original table-driven organization.
const Operation operations[] = {
    {3, 1, {{"direction", U8}, {"frequency_hz", U64}}, 0},
    {5, 1, {{"selection", U8}, {"outputs", U8}}, 0},
    {6, 1, {{"antenna", U8}, {"beam", U8}, {"subarray", U8}, {"channel", U16}, {"action", U8}}, 0},
    {6, 2, {{"antenna", U8}, {"beam", U8}, {"subarray", U8}, {"channel", U16}, {"code", U16}}, 0},
    {6, 3, {{"antenna", U8}, {"beam", U8}, {"subarray", U8}, {"table", U8}, {"value", U16}}, 0},
    {6, 4, {{"antenna", U8}, {"beam", U8}, {"subarray", U8}, {"table", U8}}, 2},
    {6, 5, {{"antenna", U8}, {"beam", U8}, {"subarray", U8}, {"code", U16}}, 0},
    {6, 6, {{"antenna", U8}, {"beam", U8}, {"subarray", U8}}, 2},
    {6, 7, {{"antenna", U8}, {"beam", U8}, {"subarray", U8}, {"table", U8}, {"code", U16}}, 0},
    {6, 8, {{"antenna", U8}, {"beam", U8}, {"subarray", U8}, {"table", U8}}, 2},
    {6,
     9,
     {{"antenna", U8}, {"beam", U8}, {"frequency_hz", F64}, {"azimuth_deg", F32}, {"elevation_deg", F32}},
     0},
    {7, 1, {{"beam", U8}, {"type", U8}, {"frequency_hz", F64}, {"azimuth_deg", F32}, {"elevation_deg", F32}}, 0},
    {7, 2, {{"beam", U8}, {"subarray", U8}, {"type", U8}, {"channel", U16}, {"enabled", U8}}, 0},
    {8, 1, {{"name", Text}, {"longitude_deg", F64}, {"latitude_deg", F64}, {"altitude_km", F64}}, 0},
    {8, 2, {{"beam", U8}, {"type", U8}, {"mode", U8}}, 0},
    {8, 3, {{"channel", U8}, {"up_frequency_hz", U64}, {"down_frequency_hz", U64}}, 0},
    {9, 1, {{"mode", U8}}, 0},
    {9, 2, {{"enabled", U8}}, 0},
    {9, 3, {{"period_ms", U32}}, 0},
    {9, 4, {{"frequency_hz", F64}, {"capture_hz", F64}, {"period_ms", U32}}, 0},
    {9,
     5,
     {{"frequency_hz", F64}, {"symbol_rate_bd", F64}, {"search_hz", F64}, {"rolloff", F32}, {"period_ms", U32}},
     0}};
const Operation* operation(quint8 p, quint8 k) {
    for (const auto& spec : operations)
        if (spec.page == p && spec.key == k) return &spec;
    return nullptr;
}
int typeSize(Type t) {
    return t == U8 ? 1 : t == U16 ? 2 : (t == U32 || t == F32) ? 4 : t == Text ? 64 : 8;
}
int operationSize(const Operation& spec) {
    int n = 0;
    for (auto f : spec.fields) n += typeSize(f.type);
    return n;
}

struct Reader {
    const QByteArray& data;
    int pos = 0;
    quint32 mask = 0;
    int bit = 0;
    template <class T> T get() {
        const auto value = qFromBigEndian<T>(data.constData() + pos);
        pos += sizeof(T);
        return value;
    }
    template <class... T> void fields(Value<T>&... targets) {
        (field(targets), ...);
    }
    void begin(int size) {
        mask = 0;
        bit = 0;
        for (int i = 0; i < size; ++i) mask = (mask << 8) | get<quint8>();
    }
    template <class T> void field(Value<T>& target, double scale = 1) {
        T value = get<T>();
        bool valid = bool(mask & (quint32(1) << bit++));
        if constexpr (std::is_floating_point<T>::value) {
            value = T(value / scale);
            valid = valid && std::isfinite(value);
        }
        if (valid)
            target = value;
        else
            target.reset();
    }
    void text(Value<Text64>& target) {
        Text64 value{};
        std::memcpy(value.data(), data.constData() + pos, 64);
        pos += 64;
        if (mask & (quint32(1) << bit++))
            target = value;
        else
            target.reset();
    }
};
template <class T> T& group(Value<T>& target) {
    if (!target) target.emplace();
    return *target;
}
struct Record {
    quint8 page, key;
    int size;
    bool (*parse)(DisplaySnapshot&, Reader&);
};
const Record records[] = {
    {1, 0xA0, 63, [](DisplaySnapshot& s, Reader& r) {
        auto& h = group(s.home);
        auto& n = h.navigation;
        r.begin(4);
        for (auto& v : h.device_state) r.field(v);
        r.fields(n.position_complete, n.heading_complete, n.position_type, n.satellite_count);
        r.fields(n.roll_deg, n.heading_deg, n.pitch_deg, n.altitude_m);
        r.fields(n.longitude_deg, n.latitude_deg, h.up_frequency_hz, h.down_frequency_hz);
        return true;
    }},
    {2, 0xA0, 146, [](DisplaySnapshot& s, Reader& r) {
        auto& l = group(s.leo);
        r.begin(2);
        r.fields(l.countdown_ms, l.current_utc_unix_ms, l.start_utc_unix_ms, l.end_utc_unix_ms);
        r.field(l.duration_s);
        r.text(l.satellite_name_utf8);
        for (auto& v : l.elevation_range_deg) r.field(v);
        for (auto& v : l.azimuth_range_deg) r.field(v);
        for (auto& v : l.stage_pointing) {
            r.fields(v.elevation_deg, v.azimuth_deg);
        }
        return true;
    }},
    {4, 0xA0, 114, [](DisplaySnapshot& s, Reader& r) {
        auto& n = group(s.navigation);
        r.begin(4);
        r.fields(n.position_complete, n.heading_complete, n.position_type, n.satellite_count);
        for (auto& v : n.angular_velocity_dps) r.field(v);
        for (auto& v : n.acceleration_mps2) r.field(v);
        for (auto& v : n.velocity_nue_mps) r.field(v);
        r.fields(n.altitude_m, n.longitude_deg, n.latitude_deg, n.roll_deg);
        r.fields(n.heading_deg, n.pitch_deg, n.navigation_time_ms, n.utc_unix_ms);
        r.fields(n.week_time_ms, n.heave_mm, n.work_mode, n.self_test_flags);
        r.fields(n.temperature_c, n.position_accuracy_m);
        return true;
    }},
    {5, 0xA0, 58, [](DisplaySnapshot& s, Reader& r) {
        auto& p = group(s.power);
        r.begin(2);
        for (auto& c : p.channels) {
            r.fields(c.voltage_v, c.current_a);
        }
        r.fields(p.input_power_w, p.temperature_c);
        return true;
    }},
    {6, 0xA0, 2, [](DisplaySnapshot& s, Reader& r) {
        r.begin(1);
        r.field(group(s.antenna).operation_kind);
        return true;
    }},
    {7, 0xA0, 24, [](DisplaySnapshot& s, Reader& r) {
        auto& w = group(s.wave);
        r.begin(2);
        r.fields(w.beam_setting_result, w.wave_control_health, w.subarray_setting_result, w.max_subarray_power);
        r.fields(w.max_power_subarray_id, w.max_temperature, w.max_temperature_subarray, w.array_number);
        r.fields(w.wave_control_status_code, w.fault_type, w.fault_subarray_id);
        return true;
    }},
    {7, 0xA1, 20, [](DisplaySnapshot& s, Reader& r) {
        const auto id = r.get<quint8>();
        if (id < 1 || id > 8) return false;
        auto& b = group(s.wave).beams[id - 1];
        r.begin(1);
        r.fields(b.azimuth_deg, b.elevation_deg, b.beam_type);
        r.field(b.frequency, 1e6);
        r.field(b.state);
        return true;
    }},
    {7, 0xA2, 10, [](DisplaySnapshot& s, Reader& r) {
        const auto id = r.get<quint8>();
        if (id < 1 || id > 12) return false;
        auto& row = group(s.wave).rx_state[id - 1];
        r.begin(1);
        for (auto& v : row) r.field(v);
        return true;
    }},
    {7, 0xA3, 10, [](DisplaySnapshot& s, Reader& r) {
        const auto id = r.get<quint8>();
        if (id < 1 || id > 8) return false;
        auto& row = group(s.wave).tx_state[id - 1];
        r.begin(1);
        for (auto& v : row) r.field(v);
        return true;
    }},
    {8, 0xA0, 19, [](DisplaySnapshot& s, Reader& r) {
        const auto id = r.get<quint8>();
        if (id < 1 || id > 8) return false;
        auto& c = group(s.high_orbit).if_channels[id - 1];
        r.begin(1);
        r.fields(c.up_frequency_hz, c.down_frequency_hz, c.state);
        return true;
    }},
    {8, 0xA1, 15, [](DisplaySnapshot& s, Reader& r) {
        const auto id = r.get<quint8>();
        if (id < 1 || id > 8) return false;
        auto& b = group(s.high_orbit).rx_beams[id - 1];
        r.begin(1);
        r.fields(b.power_state, b.converter_state, b.receiver_state, b.work_state);
        r.fields(b.work_mode, b.azimuth_deg, b.off_axis_deg);
        return true;
    }},
    {8, 0xA2, 14, [](DisplaySnapshot& s, Reader& r) {
        const auto id = r.get<quint8>();
        if (id < 1 || id > 8) return false;
        auto& b = group(s.high_orbit).tx_beams[id - 1];
        r.begin(1);
        r.fields(b.power_state, b.converter_state, b.work_state, b.work_mode);
        r.fields(b.azimuth_deg, b.off_axis_deg);
        return true;
    }},
    {8, 0xA3, 33, [](DisplaySnapshot& s, Reader& r) {
        auto& t = group(s.high_orbit).terminal;
        r.begin(1);
        r.fields(t.roll_deg, t.heading_deg, t.pitch_deg, t.altitude_m);
        r.fields(t.longitude_deg, t.latitude_deg);
        return true;
    }},
    {8, 0xA4, 17, [](DisplaySnapshot& s, Reader& r) {
        auto& c = group(s.high_orbit_calculated);
        r.begin(1);
        r.fields(c.theoretical_azimuth_deg, c.theoretical_elevation_deg, c.converted_azimuth_deg, c.converted_off_axis_deg);
        return true;
    }},
    {9, 0xA0, 7, [](DisplaySnapshot& s, Reader& r) {
        auto& v = group(s.signal_receiver);
        r.begin(1);
        r.fields(v.work_mode, v.voltage_mapping_enabled, v.report_period);
        return true;
    }},
    {9, 0xA1, 21, [](DisplaySnapshot& s, Reader& r) {
        auto& b = group(s.signal_receiver).beacon;
        r.begin(1);
        r.field(b.frequency, 1e6);
        r.fields(b.capture_range, b.refresh_period);
        return true;
    }},
    {9, 0xA2, 33, [](DisplaySnapshot& s, Reader& r) {
        auto& d = group(s.signal_receiver).detect;
        r.begin(1);
        r.field(d.carrier_frequency, 1e6);
        r.fields(d.symbol_rate, d.search_range, d.rolloff, d.refresh_period);
        return true;
    }},
};
const Record* record(quint8 p, quint8 k) {
    for (const auto& spec : records)
        if (spec.page == p && spec.key == k) return &spec;
    return nullptr;
}
DisplaySnapshot pageSnapshot(const DisplaySnapshot& s, quint8 page) {
    DisplaySnapshot out;
    switch (page) {
    case 1:
        out.home = s.home;
        break;
    case 2:
        out.leo = s.leo;
        break;
    case 4:
        out.navigation = s.navigation;
        break;
    case 5:
        out.power = s.power;
        break;
    case 6:
        out.antenna = s.antenna;
        break;
    case 7:
        out.wave = s.wave;
        break;
    case 8:
        out.high_orbit = s.high_orbit;
        out.high_orbit_calculated = s.high_orbit_calculated;
        break;
    case 9:
        out.signal_receiver = s.signal_receiver;
        break;
    }
    return out;
}
}

UiBusinessProtocol::UiBusinessProtocol(Shell shell, QObject* parent) : IBusinessProtocol(parent), m_shell(shell) {
    m_expiryTimer = new QTimer(this);
    m_expiryTimer->setInterval(500);
    connect(m_expiryTimer, &QTimer::timeout, this, [this] { expireRequests(5000); });
}

void UiBusinessProtocol::fail(const QString& error) {
    m_error = error;
    emit protocolError(error);
}

void UiBusinessProtocol::reset() {
    DisplaySnapshot cleared;
    if (m_state.home) cleared.home.emplace();
    if (m_state.leo) cleared.leo.emplace();
    if (m_state.navigation) cleared.navigation.emplace();
    if (m_state.power) cleared.power.emplace();
    if (m_state.antenna) cleared.antenna.emplace();
    if (m_state.wave) cleared.wave.emplace();
    if (m_state.high_orbit) cleared.high_orbit.emplace();
    if (m_state.high_orbit_calculated) cleared.high_orbit_calculated.emplace();
    if (m_state.signal_receiver) cleared.signal_receiver.emplace();
    m_input.clear();
    m_inside = false;
    m_pending.clear();
    m_expiryTimer->stop();
    m_state = {};
    m_error.clear();
    emit snapshotReady(cleared);
}
void UiBusinessProtocol::cancelRequest(quint16 seq) {
    m_pending.remove(seq);
    if (m_pending.isEmpty()) m_expiryTimer->stop();
}

void UiBusinessProtocol::expireRequests(int timeoutMs) {
    // Slots can cancel requests or reset the connection. Finish iteration before emitting.
    QMap<quint16, Pending> expired;
    for (auto it = m_pending.begin(); it != m_pending.end();) {
        if (it->elapsed.elapsed() < timeoutMs) {
            ++it;
            continue;
        }
        expired.insert(it.key(), it.value());
        it = m_pending.erase(it);
    }
    if (m_pending.isEmpty()) m_expiryTimer->stop();
    for (auto it = expired.cbegin(); it != expired.cend(); ++it)
        emit requestUnconfirmed(it.key(), it->page, it->command);
}

QByteArray UiBusinessProtocol::operationValue(quint8 page, quint8 key, const QVariantMap& fields,
                                              QString* error) {
    if (error) error->clear();
    QByteArray out;
    const auto* spec = operation(page, key);
    auto reject = [error](const QString& e) {
        if (error) *error = e;
        return QByteArray();
    };
    if (!spec) return reject(QStringLiteral("unsupported page/operation"));
    auto uses = [spec](const char* name) {
        for (auto field : spec->fields)
            if (qstrcmp(field.name, name) == 0) return true;
        return false;
    };
    auto between = [&fields](const char* name, int low, int high) {
        bool ok;
        const auto value = fields.value(name).toInt(&ok);
        return ok && value >= low && value <= high;
    };
    if (uses("beam") && !between("beam", 1, 8)) return reject("beam must be 1..8");
    if (page == 3 && !between("direction", 1, 2)) return reject("direction must be 1 or 2");
    if (page == 5 && (!between("selection", 0, 63) || !between("outputs", 0, 63)))
        return reject("power mask out of range");
    if (page == 6 && !between("antenna", 1, 2)) return reject("antenna must be 1 or 2");
    if (uses("subarray")) {
        const int direction = page == 6 ? fields.value("antenna").toInt() : fields.value("type").toInt();
        if ((direction != 1 && direction != 2) || !between("subarray", 1, direction == 1 ? 12 : 8))
            return reject("subarray out of range");
    }
    if (uses("table") && !between("table", 1, 255)) return reject("table must be 1..255");
    if (uses("channel") && !between("channel", page == 8 ? 1 : 0, page == 8 ? 8 : 1024))
        return reject("channel out of range");
    if (uses("action") && !between("action", 0, 1)) return reject("action must be 0 or 1");
    if (uses("enabled") && !between("enabled", 0, 1)) return reject("enabled must be 0 or 1");
    if (uses("type") && !between("type", 1, 3)) return reject("beam type must be 1..3");
    if (uses("mode") && !between("mode", 0, page == 8 ? 4 : 1)) return reject("mode out of range");
    for (auto field : spec->fields) {
        if (!fields.contains(field.name)) return reject(QStringLiteral("missing field: %1").arg(field.name));
        const auto value = fields.value(field.name);
        bool ok = false;
        if (field.type == Text) {
            const auto bytes = value.toString().toUtf8();
            if (bytes.size() > 63 || bytes.contains('\0'))
                return reject(QStringLiteral("TEXT64 exceeds 63 UTF-8 bytes or contains NUL"));
            out += bytes;
            out += QByteArray(64 - bytes.size(), 0);
        } else if (field.type == F32 || field.type == F64) {
            const double number = value.toDouble(&ok);
            if (!ok || !std::isfinite(number) ||
                (field.type == F32 && std::abs(number) > std::numeric_limits<float>::max()))
                return reject(QStringLiteral("invalid numeric field: %1").arg(field.name));
            if (field.type == F32) {
                float f = float(number);
                quint32 bits;
                std::memcpy(&bits, &f, 4);
                put(out, bits, 4);
            } else {
                quint64 bits;
                std::memcpy(&bits, &number, 8);
                put(out, bits, 8);
            }
        } else {
            const auto text = value.toString();
            const quint64 number = text.toULongLong(&ok);
            const int size = typeSize(field.type);
            if (!ok || (size < 8 && number >= (quint64(1) << (size * 8))))
                return reject(QStringLiteral("invalid integer field: %1").arg(field.name));
            put(out, number, size);
        }
    }
    return out;
}
QByteArray UiBusinessProtocol::frame(Shell shell, quint8 command, const QByteArray& body, bool downlink) {
    if (body.size() > 512) return {};
    QByteArray raw;
    raw.reserve(body.size() + 4);
    if (shell == Shell::Standard) {
        put(raw, body.size() + 1, 2);
        raw.append(char(command));
        raw += body;
        raw.append(char(sum(raw.mid(2))));
        QByteArray wire(1, char(0x7E));
        wire.reserve(raw.size() + 2);
        for (char c : raw) {
            if (quint8(c) == 0x7E || quint8(c) == 0x7D) {
                wire.append(char(0x7D));
                wire.append(char(quint8(c) ^ 0x20));
            } else
                wire.append(c);
        }
        wire.append(char(0x7E));
        return wire;
    }
    raw.append(char(command));
    put(raw, body.size() + 4, 2);
    raw += body;
    raw.append(char(sum(raw)));
    return QByteArray::fromHex(downlink ? "eb90" : "aa55") + raw + QByteArray::fromHex("146f");
}
bool UiBusinessProtocol::acceptsOutgoing(const QByteArray& frame) const {
    return m_shell == Shell::Standard ? frame.startsWith(char(0x7E)) : frame.startsWith("\xEB\x90");
}

IBusinessProtocol::Encoded UiBusinessProtocol::buildRequest(const Request& request) {
    const bool query = request.kind == Request::Query;
    QString error;
    const auto data = query ? request.queryKeys : operationValue(request.page, request.key, request.fields, &error);
    if (!error.isEmpty()) return {{}, 0, error};
    const auto frame = buildCommand(data, {{"command", query ? 0x82 : 0x80},
                                           {"page", request.page}, {"key", request.key}});
    return {frame, lastSequence(), lastError()};
}

QByteArray UiBusinessProtocol::buildCommand(const QByteArray& data, const QVariantMap& parameters) {
    m_error.clear();
    const int page = parameters.value("page").toInt();
    const int cmd = parameters.value("command", 0x80).toInt();
    const int key = parameters.value("key").toInt();
    if (page < 1 || page > 9 || (cmd != 0x80 && cmd != 0x82)) {
        fail("unsupported request");
        return {};
    }
    QByteArray tail;
    if (cmd == 0x80) {
        const auto* spec = operation(quint8(page), quint8(key));
        if (!spec || key < 1 || key > 127 || data.size() != operationSize(*spec)) {
            fail("operation VALUE length mismatch");
            return {};
        }
        for (const auto& p : m_pending)
            if (p.command == 0x80) {
                fail("operation still pending");
                return {};
            }
        tail.append(char(key));
        tail.append(char(data.size()));
        tail += data;
    } else
        for (char k : data) {
            if (!record(quint8(page), quint8(k))) {
                fail("unsupported query KEY");
                return {};
            }
            tail.append(k);
            tail.append(char(0));
        }
    if (tail.size() + 3 > 512) {
        fail("BODY exceeds 512 bytes");
        return {};
    }
    quint16 seq = m_nextSequence;
    int attempts = 0;
    while (m_pending.contains(seq) && attempts++ < 65535) {
        if (++seq == 0) seq = 1;
    }
    if (m_pending.contains(seq)) {
        fail("no free request sequence");
        return {};
    }
    QByteArray body;
    put(body, seq, 2);
    body.append(char(page));
    body += tail;
    Pending pending{quint8(cmd), quint8(page), quint8(key), {}};
    pending.elapsed.start();
    m_pending.insert(seq, pending);
    if (!m_expiryTimer->isActive()) m_expiryTimer->start();
    m_lastSequence = seq;
    m_nextSequence = seq == 65535 ? 1 : quint16(seq + 1);
    return frame(m_shell, quint8(cmd), body);
}
void UiBusinessProtocol::parseDatagram(const QByteArray& data) {
    m_input.clear();
    m_inside = false;
    parseResponse(data);
    m_input.clear();
    m_inside = false;
}
void UiBusinessProtocol::parseResponse(const QByteArray& data) {
    for (char c : data) {
        if (m_shell == Shell::Standard) {
            if (quint8(c) == 0x7E) {
                QByteArray encoded;
                encoded.swap(m_input);
                m_inside = true;
                if (!encoded.isEmpty()) consume(encoded);
            } else if (m_inside) {
                m_input.append(c);
                if (m_input.size() > 1032) {
                    m_input.clear();
                    m_inside = false;
                    fail("oversized frame");
                }
            }
        } else {
            m_input.append(c);
            while (!m_input.isEmpty()) {
                if (byte(m_input, 0) != 0xAA) {
                    m_input.remove(0, 1);
                    continue;
                }
                if (m_input.size() < 2) break;
                if (byte(m_input, 1) != 0x55) {
                    m_input.remove(0, 1);
                    continue;
                }
                if (m_input.size() < 5) break;
                const int length = u16(m_input, 3);
                if (length < 7 || length > 516) {
                    m_input.remove(0, 1);
                    fail("invalid frame length");
                    continue;
                }
                if (m_input.size() < length + 4) break;
                const auto raw = m_input.left(length + 4);
                if (raw.right(2) != QByteArray::fromHex("146f") ||
                    sum(raw.mid(2, length - 1)) != byte(raw, length + 1)) {
                    m_input.remove(0, 1);
                    fail("invalid frame tail/checksum");
                    continue;
                }
                m_input.remove(0, length + 4);
                consumeBody(byte(raw, 2), raw.mid(5, length - 4));
            }
        }
    }
}
void UiBusinessProtocol::consume(const QByteArray& encoded) {
    QByteArray raw;
    raw.reserve(encoded.size());
    for (int i = 0; i < encoded.size(); ++i) {
        auto c = byte(encoded, i);
        if (c == 0x7D) {
            if (++i >= encoded.size() || (byte(encoded, i) != 0x5E && byte(encoded, i) != 0x5D)) {
                fail("invalid escape");
                return;
            }
            c = byte(encoded, i) ^ 0x20;
        }
        raw.append(char(c));
    }
    if (raw.size() < 7 || u16(raw, 0) != raw.size() - 3 || raw.size() > 516 ||
        sum(raw.mid(2, raw.size() - 3)) != byte(raw, raw.size() - 1)) {
        fail("invalid frame length/checksum");
        return;
    }
    consumeBody(byte(raw, 2), raw.mid(3, raw.size() - 4));
}
void UiBusinessProtocol::consumeBody(quint8 command, const QByteArray& body) {
    if (body.size() < 3 || body.size() > 512 || !u16(body, 0) || byte(body, 2) < 1 || byte(body, 2) > 9) {
        fail("invalid BODY header");
        return;
    }
    const auto seq = u16(body, 0);
    const auto page = byte(body, 2);
    if (!acceptsPage(page)) return;
    const auto pending = m_pending.constFind(seq);
    if (command == 0x81) {
        if (body.size() < 6 || byte(body, 4) != body.size() - 5) {
            fail("invalid result TLV");
            return;
        }
        const auto key = byte(body, 3), result = byte(body, 5);
        const auto* spec = operation(page, key);
        const int count = result == 0x20 && spec ? spec->returnSize : 0;
        if (body.size() != 6 + count) {
            fail("invalid return data length");
            return;
        }
        if (pending == m_pending.cend() || pending->page != page ||
            (pending->command == 0x80 && pending->key != key) ||
            (pending->command == 0x82 && result != 0x28 && result != 0x29))
            return;
        if (result != 0x24)
            cancelRequest(seq);
        else
            m_pending[seq].elapsed.restart();
        emit operationResult(seq, page, key, result, body.mid(6));
        return;
    }
    if (command != 0x83 && command != 0x84) return;
    if (command == 0x83 && (pending == m_pending.cend() || pending->command != 0x82 || pending->page != page))
        return;
    // Commit only after all TLVs have been validated.
    auto next = m_state;
    bool changed = false;
    for (int pos = 3; pos < body.size();) {
        if (pos + 2 > body.size()) {
            fail("truncated TLV");
            return;
        }
        const auto key = byte(body, pos);
        const int n = byte(body, pos + 1);
        pos += 2;
        if (pos + n > body.size()) {
            fail("truncated TLV VALUE");
            return;
        }
        if (const auto* spec = record(page, key)) {
            if (n != spec->size) {
                fail("status record length mismatch");
                return;
            }
            Reader reader{body, pos};
            if (!spec->parse(next, reader) || reader.pos != pos + n) {
                fail("status record index out of range");
                return;
            }
            changed = true;
        }
        pos += n;
    }
    m_state = next;
    if (command == 0x83)
        cancelRequest(seq);
    else {
        QByteArray ack = body.left(3);
        ack.append(char(0x20));
        emit responseReady(frame(m_shell, 0x85, ack));
    }
    if (changed) emit snapshotReady(pageSnapshot(m_state, page));
}
