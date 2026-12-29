#pragma once

#include "../result_types.hpp"
#include "device_utils.hpp"
#include "protocols/steelseries_protocol.hpp"
#include <algorithm>
#include <array>
#include <span>
#include <string_view>

using namespace std::string_view_literals;

namespace headsetcontrol {

/**
 * @brief SteelSeries Arctis Nova 5/5X Gaming Headset
 *
 * Features:
 * - Sidetone (11 levels, readable)
 * - Battery status
 * - Chatmix
 * - Microphone mute LED brightness (readable on Nova 5 0x2232)
 * - Microphone volume (16 levels, readable)
 * - Inactive time (readable on Nova 5 0x2232)
 * - Volume limiter (readable)
 * - Equalizer (10 bands)
 * - Equalizer preset (4 built-in presets, readable; custom curves return EQUALIZER_PRESET_CUSTOM)
 * - Parametric equalizer (ADVANCED!)
 */
class SteelSeriesArctisNova5 : public protocols::SteelSeriesNovaDevice<SteelSeriesArctisNova5> {
public:
    static constexpr std::array<uint16_t, 2> SUPPORTED_PRODUCT_IDS {
        0x2232, // Nova 5 Base Station
        0x2253 // Nova 5X Base Station
    };

    static constexpr int EQUALIZER_BANDS          = 10;
    static constexpr float EQUALIZER_GAIN_MIN     = -10.0f;
    static constexpr float EQUALIZER_GAIN_MAX     = 10.0f;
    static constexpr float EQUALIZER_GAIN_STEP    = 0.5f;
    static constexpr uint8_t EQUALIZER_GAIN_BASE  = 20;
    static constexpr int EQUALIZER_PRESETS_COUNT  = 4;
    static constexpr float EQUALIZER_Q_FACTOR_MIN = 0.2f;
    static constexpr float EQUALIZER_Q_FACTOR_MAX = 10.0f;
    static constexpr float EQUALIZER_Q_DEFAULT    = 1.414f;
    static constexpr int EQUALIZER_FREQ_MIN       = 20;
    static constexpr int EQUALIZER_FREQ_MAX       = 20000;
    static constexpr int EQUALIZER_FREQ_DISABLED  = 20001;

    // Audio settings frame (0x20) offsets: ten 6-byte EQ bands sit at 1..60.
    static constexpr size_t EQUALIZER_PAYLOAD_OFFSET = 1;
    static constexpr size_t EQUALIZER_PAYLOAD_SIZE   = static_cast<size_t>(EQUALIZER_BANDS) * 6;
    static constexpr size_t MIC_VOLUME_OFFSET        = 61;
    static constexpr size_t SIDETONE_OFFSET          = 62;
    static constexpr size_t VOLUME_LIMITER_OFFSET    = 63;
    static constexpr uint8_t MIC_VOLUME_MAX_STEP     = 15;

    // UX settings frame (0xa0) offsets (verified on Nova 5 0x2232).
    static constexpr size_t INACTIVE_TIME_OFFSET = 1;
    static constexpr size_t MUTE_LED_OFFSET      = 2;

    // Normalised sidetone values to report for each of the eleven device steps.
    // Level 0 is "off" and reports 0; every other entry sits inside the
    // bucket mapSidetoneToDiscrete<11>() produces for that step, so a value
    // read here goes back to the same step through setSidetone(); the top
    // step reports full scale rather than its bucket's midpoint.
    static constexpr std::array<uint8_t, 11> SIDETONE_LEVELS {
        0, 16, 27, 38, 49, 60, 71, 82, 93, 104, 128
    };

    // EQ band frequencies used in default presets (little-endian)
    static constexpr std::array<uint16_t, EQUALIZER_BANDS> BAND_FREQUENCIES {
        32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
    };

    // Preset arrays (flat, bass, focus, smiley)
    static constexpr std::array<float, EQUALIZER_BANDS> PRESET_FLAT { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    static constexpr std::array<float, EQUALIZER_BANDS> PRESET_BASS { 3.5f, 5.5f, 4, 1, -1.5f, -1.5f, -1, -1, -1, -1 };
    static constexpr std::array<float, EQUALIZER_BANDS> PRESET_FOCUS { -5, -3.5f, -1, -3.5f, -2.5f, 4, 6, -3.5f, 0, 0 };
    static constexpr std::array<float, EQUALIZER_BANDS> PRESET_SMILEY { 3, 3.5f, 1.5f, -1.5f, -4, -4, -2.5f, 1.5f, 3, 4 };

    // Filter type mapping: C++ enum -> device byte
    static constexpr uint8_t getFilterByte(EqualizerFilterType type)
    {
        switch (type) {
        case EqualizerFilterType::Peaking:
            return 1;
        case EqualizerFilterType::LowPass:
            return 2;
        case EqualizerFilterType::HighPass:
            return 3;
        case EqualizerFilterType::LowShelf:
            return 4;
        case EqualizerFilterType::HighShelf:
            return 5;
        default:
            return 1; // Default to peaking
        }
    }

    std::vector<uint16_t> getProductIds() const override
    {
        return { SUPPORTED_PRODUCT_IDS.begin(), SUPPORTED_PRODUCT_IDS.end() };
    }

    std::string_view getDeviceName() const override
    {
        return "SteelSeries Arctis Nova (5/5X)"sv;
    }

    constexpr int getCapabilities() const override
    {
        return B(CAP_SIDETONE) | B(CAP_BATTERY_STATUS) | B(CAP_CHATMIX_STATUS)
            | B(CAP_MICROPHONE_MUTE_LED_BRIGHTNESS) | B(CAP_MICROPHONE_VOLUME)
            | B(CAP_INACTIVE_TIME) | B(CAP_VOLUME_LIMITER) | B(CAP_EQUALIZER_PRESET)
            | B(CAP_EQUALIZER) | B(CAP_PARAMETRIC_EQUALIZER);
    }

    constexpr capability_detail getCapabilityDetail([[maybe_unused]] enum capabilities cap) const override
    {
        // All capabilities use interface 3
        return { .usagepage = 0xffc0, .usageid = 0x1, .interface_id = 3 };
    }

    /// Equalizer bands (offset 1..60), microphone volume (offset 61), sidetone
    /// (offset 62), and volume limiter (offset 63) are read back out of the 0x20
    /// audio settings frame shared across Nova 5 (0x2232) and Nova 5X (0x2253).
    /// CAP_SIDETONE is also advertised as CAP_SIDETONE_STATUS through
    /// getAdvertisedCapabilities().
    ///
    /// UX settings (0xa0: inactive time, mic mute LED brightness) are verified
    /// on 0x2232 only, so gate those two reads on the matched product ID until
    /// a 5X owner confirms 0xa0.
    int getReadableCapabilities() const override
    {
        int readable = B(CAP_SIDETONE) | B(CAP_EQUALIZER_PRESET)
            | B(CAP_MICROPHONE_VOLUME) | B(CAP_VOLUME_LIMITER);
        if (getMatchedProductId() == 0x2232) {
            readable |= B(CAP_INACTIVE_TIME) | B(CAP_MICROPHONE_MUTE_LED_BRIGHTNESS);
        }
        return readable;
    }

    std::optional<EqualizerInfo> getEqualizerInfo() const override
    {
        return EqualizerInfo {
            .bands_count    = EQUALIZER_BANDS,
            .bands_baseline = 0,
            .bands_step     = EQUALIZER_GAIN_STEP,
            .bands_min      = static_cast<int>(EQUALIZER_GAIN_MIN),
            .bands_max      = static_cast<int>(EQUALIZER_GAIN_MAX)
        };
    }

    uint8_t getEqualizerPresetsCount() const override
    {
        return EQUALIZER_PRESETS_COUNT;
    }

    std::optional<EqualizerPresets> getEqualizerPresets() const override
    {
        EqualizerPresets presets;
        presets.presets = {
            { "Flat", std::vector<float>(PRESET_FLAT.begin(), PRESET_FLAT.end()) },
            { "Bass", std::vector<float>(PRESET_BASS.begin(), PRESET_BASS.end()) },
            { "Focus", std::vector<float>(PRESET_FOCUS.begin(), PRESET_FOCUS.end()) },
            { "Smiley", std::vector<float>(PRESET_SMILEY.begin(), PRESET_SMILEY.end()) }
        };
        return presets;
    }

    std::optional<ParametricEqualizerInfo> getParametricEqualizerInfo() const override
    {
        // Supported filters: LowShelf, LowPass, Peaking, HighPass, HighShelf
        int supported_filters = B(static_cast<int>(EqualizerFilterType::LowShelf))
            | B(static_cast<int>(EqualizerFilterType::LowPass))
            | B(static_cast<int>(EqualizerFilterType::Peaking))
            | B(static_cast<int>(EqualizerFilterType::HighPass))
            | B(static_cast<int>(EqualizerFilterType::HighShelf));

        return ParametricEqualizerInfo {
            .bands_count  = EQUALIZER_BANDS,
            .gain_base    = 0.0f,
            .gain_step    = EQUALIZER_GAIN_STEP,
            .gain_min     = EQUALIZER_GAIN_MIN,
            .gain_max     = EQUALIZER_GAIN_MAX,
            .q_factor_min = EQUALIZER_Q_FACTOR_MIN,
            .q_factor_max = EQUALIZER_Q_FACTOR_MAX,
            .freq_min     = EQUALIZER_FREQ_MIN,
            .freq_max     = EQUALIZER_FREQ_MAX,
            .filter_types = supported_filters
        };
    }

    // Helper: save state (2 commands)
    Result<void> saveStateNova5(hid_device* device_handle) const
    {
        std::array<uint8_t, 2> save1 { 0x0, 0x09 };
        auto result1 = writeHID(device_handle, save1, MSG_SIZE);
        if (!result1) {
            return result1.error();
        }

        std::array<uint8_t, 3> save2 { 0x0, 0x35, 0x01 };
        auto result2 = writeHID(device_handle, save2, MSG_SIZE);
        if (!result2) {
            return result2.error();
        }

        return {};
    }

    // Rich Results V2 API
    Result<BatteryResult> getBattery(hid_device* device_handle) override
    {
        auto status_result = readDeviceStatus(device_handle);
        if (!status_result) {
            return status_result.error();
        }

        auto& data = *status_result;
        if (data.size() < 16) {
            return DeviceError::protocolError("Response too short");
        }

        // Check if headset is online
        constexpr uint8_t HEADSET_OFFLINE  = 0x02;
        constexpr uint8_t HEADSET_CHARGING = 0x01;

        if (data[1] == HEADSET_OFFLINE) {
            return DeviceError::deviceOffline("Headset not connected");
        }

        enum battery_status status = BATTERY_AVAILABLE;
        if (data[4] == HEADSET_CHARGING) {
            status = BATTERY_CHARGING;
        }

        int level = data[3]; // Already in percentage

        return BatteryResult {
            .level_percent = level,
            .status        = status,
            .raw_data      = data
        };
    }

    Result<SidetoneResult> setSidetone(hid_device* device_handle, uint8_t level) override
    {
        // Nova 5 supports 11 levels (0x00-0x0a)
        uint8_t mapped = mapSidetoneToDiscrete<11>(level);

        std::array<uint8_t, 3> cmd { 0x0, 0x39, mapped };
        if (auto result = writeHID(device_handle, cmd, MSG_SIZE); !result) {
            return result.error();
        }

        if (auto result = saveStateNova5(device_handle); !result) {
            return result.error();
        }

        return SidetoneResult {
            .current_level = level,
            .min_level     = 0,
            .max_level     = 128,
            .device_min    = 0x00,
            .device_max    = 0x0a
        };
    }

    Result<SidetoneResult> getSidetone(hid_device* device_handle) override
    {
        // 0x39 is write-only on this family, so the level comes out of the
        // audio settings frame: ten 6-byte EQ bands at offset 1, then
        // mic_volume (61), sidetone (62) and volume_limiter (63).
        //
        // No connection check on purpose: with the headset switched off the
        // dongle still answers 0x20 from its own cache, so this reports the
        // stored level rather than failing — the same choice as getChatmix().
        auto reply = readAudioSettings(device_handle);
        if (!reply) {
            return reply.error();
        }

        if (reply->bytes_read < SIDETONE_OFFSET + 1) {
            return DeviceError::protocolError("SteelSeries settings response too short");
        }

        const uint8_t raw_level = reply->data[SIDETONE_OFFSET];
        if (raw_level >= SIDETONE_LEVELS.size()) {
            return DeviceError::protocolError("Invalid SteelSeries sidetone value");
        }

        return SidetoneResult {
            .current_level = SIDETONE_LEVELS[raw_level],
            .min_level     = 0,
            .max_level     = 128,
            .device_min    = 0x00,
            .device_max    = 0x0a,
            .is_muted      = raw_level == 0,
            .device_level  = raw_level
        };
    }

    Result<InactiveTimeResult> setInactiveTime(hid_device* device_handle, uint8_t minutes) override
    {
        if (minutes > 90) {
            return DeviceError::invalidParameter("Inactive time must be between 0 and 90 minutes");
        }

        std::array<uint8_t, 3> cmd { 0x0, 0xA3, minutes };

        auto result = writeHID(device_handle, cmd, MSG_SIZE);
        if (!result) {
            return result.error();
        }

        return InactiveTimeResult {
            .minutes     = minutes,
            .min_minutes = 0,
            .max_minutes = 90
        };
    }

    Result<InactiveTimeResult> getInactiveTime(hid_device* device_handle) override
    {
        if (getMatchedProductId() != 0x2232) {
            return DeviceError::notSupported(
                "Reading inactive time is only verified for the Arctis Nova 5 (0x2232)");
        }

        auto reply = readUxSettings(device_handle);
        if (!reply) {
            return reply.error();
        }

        if (reply->bytes_read < INACTIVE_TIME_OFFSET + 1) {
            return DeviceError::protocolError("SteelSeries UX settings response too short");
        }

        const uint8_t minutes = reply->data[INACTIVE_TIME_OFFSET];
        if (minutes > 90) {
            return DeviceError::protocolError("Invalid SteelSeries inactive time value");
        }

        return InactiveTimeResult {
            .minutes     = minutes,
            .min_minutes = 0,
            .max_minutes = 90
        };
    }

    Result<MicVolumeResult> setMicVolume(hid_device* device_handle, uint8_t volume) override
    {
        // 16 levels: 0x00 to 0x0F
        uint8_t mapped = volume / 8;
        if (mapped == 16)
            mapped = 15;

        std::array<uint8_t, 3> cmd { 0x0, 0x37, mapped };
        auto write_result = writeHID(device_handle, cmd, MSG_SIZE);
        if (!write_result) {
            return write_result.error();
        }

        auto save_result = saveStateNova5(device_handle);
        if (!save_result) {
            return save_result.error();
        }

        return MicVolumeResult {
            .volume     = volume,
            .min_volume = 0,
            .max_volume = 128
        };
    }

    Result<MicVolumeResult> getMicVolume(hid_device* device_handle) override
    {
        auto reply = readAudioSettings(device_handle);
        if (!reply) {
            return reply.error();
        }

        if (reply->bytes_read < MIC_VOLUME_OFFSET + 1) {
            return DeviceError::protocolError("SteelSeries settings response too short");
        }

        const uint8_t raw_level = reply->data[MIC_VOLUME_OFFSET];
        if (raw_level > MIC_VOLUME_MAX_STEP) {
            return DeviceError::protocolError("Invalid SteelSeries microphone volume value");
        }

        // Top step reports full scale (128) rather than its bucket's lower bound (120),
        // matching getSidetone(). Every value round-trips through setMicVolume() (volume / 8).
        const uint8_t normalized = raw_level == MIC_VOLUME_MAX_STEP
            ? static_cast<uint8_t>(128)
            : static_cast<uint8_t>(raw_level * 8);

        return MicVolumeResult {
            .volume     = normalized,
            .min_volume = 0,
            .max_volume = 128
        };
    }

    Result<MicMuteLedBrightnessResult> setMicMuteLedBrightness(hid_device* device_handle, uint8_t brightness) override
    {
        // Mapping: 0=off, 1=low, 2=medium (0x04), 3=high (0x0a)
        uint8_t mapped = brightness;
        if (brightness == 2) {
            mapped = 0x04;
        } else if (brightness == 3) {
            mapped = 0x0A;
        }

        std::array<uint8_t, 3> cmd { 0x0, 0xAE, mapped };
        auto write_result = writeHID(device_handle, cmd, MSG_SIZE);
        if (!write_result) {
            return write_result.error();
        }

        auto save_result = saveStateNova5(device_handle);
        if (!save_result) {
            return save_result.error();
        }

        return MicMuteLedBrightnessResult {
            .brightness     = brightness,
            .min_brightness = 0,
            .max_brightness = 3
        };
    }

    Result<MicMuteLedBrightnessResult> getMicMuteLedBrightness(hid_device* device_handle) override
    {
        if (getMatchedProductId() != 0x2232) {
            return DeviceError::notSupported(
                "Reading microphone mute LED brightness is only verified for the Arctis Nova 5 (0x2232)");
        }

        auto reply = readUxSettings(device_handle);
        if (!reply) {
            return reply.error();
        }

        if (reply->bytes_read < MUTE_LED_OFFSET + 1) {
            return DeviceError::protocolError("SteelSeries UX settings response too short");
        }

        uint8_t normalized = 0;
        switch (reply->data[MUTE_LED_OFFSET]) {
        case 0x00:
            normalized = 0;
            break;
        case 0x01:
            normalized = 1;
            break;
        case 0x04:
            normalized = 2;
            break;
        case 0x0A:
            normalized = 3;
            break;
        default:
            return DeviceError::protocolError("Invalid SteelSeries mic mute LED brightness value");
        }

        return MicMuteLedBrightnessResult {
            .brightness     = normalized,
            .min_brightness = 0,
            .max_brightness = 3
        };
    }

    Result<VolumeLimiterResult> setVolumeLimiter(hid_device* device_handle, bool enabled) override
    {
        std::array<uint8_t, 3> cmd { 0x0, 0x27, static_cast<uint8_t>(enabled ? 1 : 0) };
        auto write_result = writeHID(device_handle, cmd, MSG_SIZE);
        if (!write_result) {
            return write_result.error();
        }

        auto save_result = saveStateNova5(device_handle);
        if (!save_result) {
            return save_result.error();
        }

        return VolumeLimiterResult { .enabled = enabled };
    }

    Result<VolumeLimiterResult> getVolumeLimiter(hid_device* device_handle) override
    {
        auto reply = readAudioSettings(device_handle);
        if (!reply) {
            return reply.error();
        }

        if (reply->bytes_read < VOLUME_LIMITER_OFFSET + 1) {
            return DeviceError::protocolError("SteelSeries settings response too short");
        }

        const uint8_t raw_enabled = reply->data[VOLUME_LIMITER_OFFSET];
        if (raw_enabled > 1) {
            return DeviceError::protocolError("Invalid SteelSeries volume limiter value");
        }

        return VolumeLimiterResult { .enabled = raw_enabled != 0 };
    }

    Result<ChatmixResult> getChatmix(hid_device* device_handle) override
    {
        auto status_result = readDeviceStatus(device_handle);
        if (!status_result) {
            return status_result.error();
        }

        auto& data = *status_result;
        if (data.size() < 7) {
            return DeviceError::protocolError("Response too short for chatmix");
        }

        // Note: Don't check for offline here - the dongle always reports valid
        // chatmix data even when the headset is disconnected.

        // Chatmix data: game volume at byte 5, chat volume at byte 6
        // Values range from 0 to 100
        int game_raw = data[5];
        int chat_raw = data[6];

        // Map to normalized chatmix value (0-128, 64 = center)
        int game  = map(game_raw, 0, 100, 0, 64);
        int chat  = map(chat_raw, 0, 100, 0, -64);
        int level = 64 - (chat + game);

        // Calculate percentages
        int game_pct = game_raw;
        int chat_pct = chat_raw;

        return ChatmixResult {
            .level               = level,
            .game_volume_percent = game_pct,
            .chat_volume_percent = chat_pct
        };
    }

    Result<EqualizerPresetResult> setEqualizerPreset(hid_device* device_handle, uint8_t preset) override
    {
        const std::array<float, EQUALIZER_BANDS>* preset_values;
        switch (preset) {
        case 0:
            preset_values = &PRESET_FLAT;
            break;
        case 1:
            preset_values = &PRESET_BASS;
            break;
        case 2:
            preset_values = &PRESET_FOCUS;
            break;
        case 3:
            preset_values = &PRESET_SMILEY;
            break;
        default:
            return DeviceError::invalidParameter("Device only supports presets 0-3");
        }

        // Build equalizer settings from preset
        EqualizerSettings settings;
        settings.bands.assign(preset_values->begin(), preset_values->end());

        auto result = setEqualizer(device_handle, settings);
        if (!result) {
            return result.error();
        }

        return EqualizerPresetResult { .preset = preset, .total_presets = EQUALIZER_PRESETS_COUNT };
    }

    // Encode ten graphic EQ bands into the 60-byte wire layout shared by
    // setEqualizer() (bytes 2..61 of 0x33) and getEqualizerPreset() (bytes 1..60 of 0x20).
    static Result<std::array<uint8_t, EQUALIZER_PAYLOAD_SIZE>> encodeEqualizerBands(
        std::span<const float> bands)
    {
        if (bands.size() != static_cast<size_t>(EQUALIZER_BANDS)) {
            return DeviceError::invalidParameter("Device requires exactly 10 equalizer bands");
        }

        std::array<uint8_t, EQUALIZER_PAYLOAD_SIZE> payload {};
        for (size_t i = 0; i < static_cast<size_t>(EQUALIZER_BANDS); ++i) {
            const float gain_value = bands[i];
            if (gain_value < EQUALIZER_GAIN_MIN || gain_value > EQUALIZER_GAIN_MAX) {
                return DeviceError::invalidParameter("Gain values must be between -10 and +10");
            }

            const uint8_t raw_gain = static_cast<uint8_t>(EQUALIZER_GAIN_BASE + gain_value * 2);

            // Gain flag: 0x01 for baseline, 0x04 for first band with non-baseline gain,
            // 0x05 for last band with non-baseline gain.
            uint8_t gain_flag = 0x01;
            if (raw_gain != EQUALIZER_GAIN_BASE) {
                if (i == 0) {
                    gain_flag = 0x04;
                } else if (i == static_cast<size_t>(EQUALIZER_BANDS - 1)) {
                    gain_flag = 0x05;
                }
            }

            // Each band: 2 bytes frequency (LE), 1 byte gain flag, 1 byte gain, 2 bytes Q-factor (LE)
            const uint16_t freq = BAND_FREQUENCIES[i];
            payload[6 * i]      = static_cast<uint8_t>(freq & 0xFF); // Frequency low byte
            payload[6 * i + 1]  = static_cast<uint8_t>((freq >> 8) & 0xFF); // Frequency high byte
            payload[6 * i + 2]  = gain_flag;
            payload[6 * i + 3]  = raw_gain;
            // Default Q-factor: 1.414 * 1000 = 1414 = 0x0586
            payload[6 * i + 4] = 0x86;
            payload[6 * i + 5] = 0x05;
        }

        return payload;
    }

    Result<EqualizerPresetResult> getEqualizerPreset(hid_device* device_handle) override
    {
        auto reply = readAudioSettings(device_handle);
        if (!reply) {
            return reply.error();
        }

        if (reply->bytes_read < EQUALIZER_PAYLOAD_OFFSET + EQUALIZER_PAYLOAD_SIZE) {
            return DeviceError::protocolError("SteelSeries settings response too short");
        }

        const std::span<const uint8_t> active(
            reply->data.data() + EQUALIZER_PAYLOAD_OFFSET, EQUALIZER_PAYLOAD_SIZE);

        constexpr std::array<const std::array<float, EQUALIZER_BANDS>*, EQUALIZER_PRESETS_COUNT> PRESETS {
            &PRESET_FLAT, &PRESET_BASS, &PRESET_FOCUS, &PRESET_SMILEY
        };

        for (size_t i = 0; i < PRESETS.size(); ++i) {
            auto expected = encodeEqualizerBands(*PRESETS[i]);
            if (!expected) {
                return expected.error();
            }
            if (std::equal(active.begin(), active.end(), expected->begin())) {
                return EqualizerPresetResult {
                    .preset        = static_cast<uint8_t>(i),
                    .total_presets = EQUALIZER_PRESETS_COUNT
                };
            }
        }

        // Any curve that does not match all 60 bytes (including GG curves with
        // different Q/filter bytes or parametric EQ curves) is a valid custom EQ.
        return EqualizerPresetResult {
            .preset        = EQUALIZER_PRESET_CUSTOM,
            .total_presets = EQUALIZER_PRESETS_COUNT
        };
    }

    Result<EqualizerResult> setEqualizer(hid_device* device_handle, const EqualizerSettings& settings) override
    {
        auto payload = encodeEqualizerBands(settings.bands);
        if (!payload) {
            return payload.error();
        }

        std::array<uint8_t, MSG_SIZE> data {};
        data[0] = 0x0;
        data[1] = 0x33;
        std::copy(payload->begin(), payload->end(), data.begin() + 2);

        auto write_result = writeHID(device_handle, data, MSG_SIZE);
        if (!write_result) {
            return write_result.error();
        }

        auto save_result = saveStateNova5(device_handle);
        if (!save_result) {
            return save_result.error();
        }

        return EqualizerResult {};
    }

    Result<ParametricEqualizerResult> setParametricEqualizer(hid_device* device_handle, const ParametricEqualizerSettings& settings) override
    {
        if (settings.size() > EQUALIZER_BANDS) {
            return DeviceError::invalidParameter("Device only supports up to 10 equalizer bands");
        }

        std::array<uint8_t, MSG_SIZE> data {};
        data[0] = 0x0;
        data[1] = 0x33;

        // Write provided bands
        for (int i = 0; i < settings.size(); i++) {
            const auto& band = settings.bands[i];

            // Validate frequency
            if (band.frequency != EQUALIZER_FREQ_DISABLED) {
                if (band.frequency < EQUALIZER_FREQ_MIN || band.frequency > EQUALIZER_FREQ_MAX) {
                    return DeviceError::invalidParameter("Frequency must be between 20 and 20000 Hz");
                }
            }

            // Validate Q-factor
            if (band.q_factor < EQUALIZER_Q_FACTOR_MIN || band.q_factor > EQUALIZER_Q_FACTOR_MAX) {
                return DeviceError::invalidParameter("Q-factor must be between 0.2 and 10.0");
            }

            // Validate gain
            if (band.gain < EQUALIZER_GAIN_MIN || band.gain > EQUALIZER_GAIN_MAX) {
                return DeviceError::invalidParameter("Gain must be between -10 and +10");
            }

            // Write frequency (LE)
            uint16_t freq       = static_cast<uint16_t>(band.frequency);
            data[2 + 6 * i]     = freq & 0xFF;
            data[2 + 6 * i + 1] = (freq >> 8) & 0xFF;

            // Write filter type
            data[2 + 6 * i + 2] = getFilterByte(band.type);

            // Write gain
            data[2 + 6 * i + 3] = static_cast<uint8_t>((band.gain + 10.0f) * 2.0f);

            // Write Q-factor (LE)
            uint16_t q          = static_cast<uint16_t>(band.q_factor * 1000);
            data[2 + 6 * i + 4] = q & 0xFF;
            data[2 + 6 * i + 5] = (q >> 8) & 0xFF;
        }

        // Fill remaining bands with disabled band
        for (int i = settings.size(); i < EQUALIZER_BANDS; i++) {
            // Disabled frequency
            uint16_t freq       = EQUALIZER_FREQ_DISABLED;
            data[2 + 6 * i]     = freq & 0xFF;
            data[2 + 6 * i + 1] = (freq >> 8) & 0xFF;

            // Peaking filter type
            data[2 + 6 * i + 2] = getFilterByte(EqualizerFilterType::Peaking);

            // Gain = 0 -> raw value = 20
            data[2 + 6 * i + 3] = EQUALIZER_GAIN_BASE;

            // Default Q-factor: 1.414 * 1000 = 1414 = 0x0586
            data[2 + 6 * i + 4] = 0x86;
            data[2 + 6 * i + 5] = 0x05;
        }

        auto write_result = writeHID(device_handle, data, MSG_SIZE);
        if (!write_result) {
            return write_result.error();
        }

        auto save_result = saveStateNova5(device_handle);
        if (!save_result) {
            return save_result.error();
        }

        return ParametricEqualizerResult {};
    }
};
} // namespace headsetcontrol
