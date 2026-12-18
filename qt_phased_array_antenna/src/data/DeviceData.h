#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <QMetaType>

// Normalized inner business data (field-table draft v0.1).
// These are application values, NOT a packed wire layout. Empty values are unavailable.
// Units are already the fixed UI units; unknown enums retain their numeric code.
namespace DeviceData {
template<class T> using Value = std::optional<T>;
using Text64 = std::array<std::uint8_t, 64>;
constexpr std::size_t PowerChannels = 6;
constexpr std::size_t Beams = 8;
constexpr std::size_t RxSubarrays = 12;
constexpr std::size_t TxSubarrays = 8;

struct PowerChannelStatus { Value<float> voltage_v, current_a; };
struct PowerStatus {
    std::array<PowerChannelStatus, PowerChannels> channels;
    Value<float> input_power_w, temperature_c;
};
struct PowerOutputSetting { std::array<std::uint8_t, PowerChannels> target{}; };

struct NavigationStatus {
    Value<std::uint8_t> position_complete, heading_complete, position_type;
    Value<std::uint16_t> satellite_count;
    std::array<Value<float>, 3> angular_velocity_dps, acceleration_mps2, velocity_nue_mps;
    Value<float> altitude_m;
    Value<double> longitude_deg, latitude_deg;
    Value<float> roll_deg, heading_deg, pitch_deg;
    Value<std::uint64_t> navigation_time_ms;
    Value<std::int64_t> utc_unix_ms;
    Value<std::uint32_t> week_time_ms;
    Value<std::int32_t> heave_mm;
    Value<std::uint8_t> work_mode;
    Value<std::uint32_t> self_test_flags;
    Value<float> temperature_c, position_accuracy_m;
};
struct VfFrequencySetting { std::uint8_t target{}; std::uint32_t frequency_mhz{}; };

struct AntennaSelector { std::uint8_t antenna{}, beam_id{}, subarray_id{}; };
struct RfSwitchSetting {
    AntennaSelector selector;
    std::uint16_t channel_selector{};
    std::uint8_t action{};
};
struct PhaseAttenuationSetting {
    AntennaSelector selector;
    std::uint16_t channel_selector{}, code{};
};
// Complete existing UI request targets; this does not define a wire layout/enum.
struct CalibrationWrite { AntennaSelector selector; std::uint8_t table_id{}; std::uint16_t value{}; };
struct CalibrationRead { AntennaSelector selector; std::uint8_t table_id{}; };
struct ControlCodeWrite { AntennaSelector selector; std::uint16_t code{}; };
struct ControlCodeRead { AntennaSelector selector; };
struct WeightCodeWrite { AntennaSelector selector; std::uint8_t table_id{}; std::uint16_t code{}; };
struct WeightCodeRead { AntennaSelector selector; std::uint8_t table_id{}; };
struct BeamPointingSetting { AntennaSelector selector; double frequency{}; float azimuth_deg{}, elevation_deg{}; };
struct AntennaResponseInfo { Value<std::uint8_t> operation_kind; };

struct WaveBeamStatus {
    Value<float> azimuth_deg, elevation_deg;
    Value<std::uint8_t> beam_type;
    Value<double> frequency; // Existing UI unit to be confirmed; no implicit conversion here.
    Value<std::uint8_t> state;
};
struct WaveControlStatus {
    Value<std::uint8_t> beam_setting_result, wave_control_health;
    std::array<WaveBeamStatus, Beams> beams;
    Value<std::uint8_t> subarray_setting_result;
    std::array<std::array<Value<std::uint8_t>, Beams>, RxSubarrays> rx_state;
    std::array<std::array<Value<std::uint8_t>, Beams>, TxSubarrays> tx_state;
    Value<float> max_subarray_power;
    Value<std::uint8_t> max_power_subarray_id;
    Value<float> max_temperature;
    Value<std::uint8_t> max_temperature_subarray;
    Value<std::uint16_t> array_number;
    Value<std::uint32_t> wave_control_status_code;
    Value<std::uint16_t> fault_type;
    Value<std::uint8_t> fault_subarray_id;
};
struct WaveBeamSetting {
    std::uint8_t beam_id{}, beam_type{};
    double frequency{};
    float azimuth_deg{}, elevation_deg{};
};
struct WaveSubarraySetting {
    std::uint8_t beam_id{}, subarray_id{}, beam_type{};
    std::uint16_t rf_channel{};
    std::uint8_t enabled{};
};

struct IfChannelStatus {
    Value<std::uint64_t> up_frequency_hz, down_frequency_hz;
    Value<std::uint8_t> state;
};
struct RxBeamStatus {
    Value<std::uint8_t> power_state, converter_state, receiver_state, work_state, work_mode;
    Value<float> azimuth_deg, off_axis_deg;
};
struct TxBeamStatus {
    Value<std::uint8_t> power_state, converter_state, work_state, work_mode;
    Value<float> azimuth_deg, off_axis_deg;
};
struct TerminalStatus {
    Value<float> roll_deg, heading_deg, pitch_deg, altitude_m;
    Value<double> longitude_deg, latitude_deg;
};
struct HighOrbitStatus {
    std::array<IfChannelStatus, Beams> if_channels;
    std::array<RxBeamStatus, Beams> rx_beams;
    std::array<TxBeamStatus, Beams> tx_beams;
    TerminalStatus terminal;
};
struct SatelliteSetting {
    Text64 name_utf8{};
    double longitude_deg{}, latitude_deg{}, altitude_km{};
};
struct HighOrbitWorkSetting { std::uint8_t beam_id{}, beam_type{}, mode{}; };
struct IfChannelSetting {
    std::uint8_t channel_id{};
    std::uint64_t up_frequency_hz{}, down_frequency_hz{};
};
struct HighOrbitCalculated {
    Value<float> theoretical_azimuth_deg, theoretical_elevation_deg;
    Value<float> converted_azimuth_deg, converted_off_axis_deg;
};

struct BeaconParameters {
    Value<double> frequency, capture_range;
    Value<std::uint32_t> refresh_period;
};
struct DetectionParameters {
    Value<double> carrier_frequency, symbol_rate, search_range;
    Value<float> rolloff;
    Value<std::uint32_t> refresh_period;
};
// Shared field definitions; distinct objects must be used for requested and readback values.
struct SignalReceiverReadback {
    Value<std::uint8_t> work_mode, voltage_mapping_enabled;
    Value<std::uint32_t> report_period;
    BeaconParameters beacon;
    DetectionParameters detect;
};
struct SignalReceiverSetting {
    Value<std::uint8_t> work_mode, voltage_mapping_enabled;
    Value<std::uint32_t> report_period;
    BeaconParameters beacon;
    DetectionParameters detect;
};

struct HomeViewData {
    std::array<Value<std::uint8_t>, 6> device_state;
    NavigationStatus navigation; // Explicit source: not silently copied from another receiver.
    Value<std::uint64_t> up_frequency_hz, down_frequency_hz;
};
struct StagePointing { Value<float> elevation_deg, azimuth_deg; };
using LeoStages = std::array<StagePointing, 3>;
struct LeoViewData {
    Value<std::int64_t> countdown_ms, current_utc_unix_ms, start_utc_unix_ms, end_utc_unix_ms;
    Value<std::uint64_t> duration_s;
    Value<Text64> satellite_name_utf8;
    std::array<Value<float>, 2> elevation_range_deg, azimuth_range_deg;
    LeoStages stage_pointing;
};

// Present groups replace that group's display; absent groups leave other pages unchanged.
// Individual empty fields clear stale values. No values are synthesized by the receiver.
struct DisplaySnapshot {
    Value<PowerStatus> power;
    Value<NavigationStatus> navigation;
    Value<AntennaResponseInfo> antenna;
    Value<WaveControlStatus> wave;
    Value<HighOrbitStatus> high_orbit;
    Value<HighOrbitCalculated> high_orbit_calculated;
    Value<SignalReceiverReadback> signal_receiver;
    Value<HomeViewData> home;
    Value<LeoViewData> leo;
};
static_assert(sizeof(float) == 4 && sizeof(double) == 8, "Field draft requires 32/64-bit floats");
}
Q_DECLARE_METATYPE(DeviceData::DisplaySnapshot)
