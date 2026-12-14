#pragma once
#include "iProtocol.h"
#include <QMap>
#include <QVector>

// Controller side of terminal_modem. Registration/dispatch follows the firmware;
// no MCU drivers, hardware actions, process globals or packed-struct casts.
class TerminalModemProtocol : public IProtocol {
    Q_OBJECT
public:
    enum Command : quint8 {
        SetBeamOne = 0x80, SetResponse = 0x81, Query = 0x82,
        QueryResponse = 0x83, Proactive = 0x84, ProactiveResponse = 0x85,
        FactoryQuery = 0x86, FactoryResponse = 0x87,
        SetBeamTwo = 0x90, SetBeamThree = 0xA0, SetBeamFour = 0xB0,
        SetFourMultiplexOne = 0xC0
    };
    enum class LengthPolicy { Strict, SourceCompatible };
    struct Parameter {
        quint8 key_word = 0;
        QByteArray value;
    };
    struct Frame {
        quint8 order_word = 0;
        quint16 frame_length = 0;
        QVector<Parameter> parameters;
        QMap<quint8, quint8> results;
        QVariantMap values;
        bool source_length_compatibility = false;
    };

    explicit TerminalModemProtocol(QObject* parent = nullptr);
    // data is the unescaped parameter body, para["order_word"] is required.
    QByteArray buildCommand(const QByteArray& data, const QVariantMap& para = {}) override;
    QByteArray buildSetCommand(quint8 orderWord, const QVector<Parameter>& parameters);
    QByteArray buildQueryCommand(bool factory = false);
    QByteArray buildProactiveResponse(const QMap<quint8, quint8>& results);
    void parseResponse(const QByteArray& data) override; // arbitrary byte chunks
    void parseDatagram(const QByteArray& data) override; // never join separate UDP packets
    void reset() override;
    bool acceptsOutgoing(const QByteArray& frame) const override { return frame.startsWith(char(0x7E)); }
    void setLengthPolicy(LengthPolicy policy) { m_lengthPolicy = policy; }
    const QVariantMap& values() const { return m_values; }
    const QMap<quint8, quint8>& results() const { return m_results; }
    const QString& lastError() const { return m_lastError; }

signals:
    void frameReceived(const TerminalModemProtocol::Frame& frame);
    // Only a valid 84 with recognized fields proposes a reply. No I/O here.
    void responseReady(const QByteArray& frame);
    void protocolError(const QString& message);
    void unknownParameter(quint8 orderWord, quint8 keyWord, const QByteArray& value);

private:
    using ParameterFunc = void (TerminalModemProtocol::*)(Frame&, const Parameter&, int);
    struct key_word_map_frame_func {
        quint8 key_word;
        int parame_length; // -1: bounded factory string
        const char* name;
        ParameterFunc key_word_func;
    };
    struct order_word_map_func {
        quint8 order_word;
        bool (TerminalModemProtocol::*order_word_func)(Frame&, const QByteArray&);
    };
    static const key_word_map_frame_func gkwmff_read[];
    static const key_word_map_frame_func gkwmff_factory[];
    static const key_word_map_frame_func gkwmff_app[];
    static const order_word_map_func gowmf[];
    bool fail(const QString& error);
    QByteArray send_frame_escape_process(quint8 command, const QByteArray& body);
    void recv_moderm_info_analysis(const QByteArray& escaped);
    bool control_parameter_read_analysis(Frame&, const QByteArray&);
    bool recv_moderm_info_factory_info(Frame&, const QByteArray&);
    bool recv_moderm_info_app_frame(Frame&, const QByteArray&);
    bool recv_moderm_info_set_cmd_ack(Frame&, const QByteArray&);
    bool parameter_analysis(Frame&, const QByteArray&, const key_word_map_frame_func*, int);
    bool validate_write_body(quint8 command, const QByteArray& body);
    void scalar_info_analysis(Frame&, const Parameter&, int);
    void antenna_beam_point_angle_info_analysis(Frame&, const Parameter&, int);
    void star_cutting_instruct_info_analysis(Frame&, const Parameter&, int);
    void antenna_ability_info_analysis(Frame&, const Parameter&, int);
    void tod_info_analysis(Frame&, const Parameter&, int);
    static quint8 moderm_get_check_sum(const QByteArray& data);
    QByteArray m_pending;
    bool m_inFrame = false;
    QVariantMap m_values;
    QMap<quint8, quint8> m_results;
    QString m_lastError;
    LengthPolicy m_lengthPolicy = LengthPolicy::SourceCompatible;
};
Q_DECLARE_METATYPE(TerminalModemProtocol::Frame)
