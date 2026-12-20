#pragma once

#include "../../utility.hpp"
#include "logitech_centurion_protocol.hpp"
#include "result_types.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace headsetcontrol::protocols {

/**
 * @brief Audio features shared by Logitech Centurion headsets (G325, G522, G PRO X 3).
 *
 * Battery (0x0104), sidetone (0x0604), voice prompts (0x060b) and the playback
 * parametric equalizer (0x020d) use the same payloads on these headsets; only the
 * equalizer presets that G HUB ships differ, so each device provides its own.
 * The mic mute LED (0x0601) is the same on the G325 and G522, which advertise it;
 * it was not checked on the G PRO X 3.
 */
class LogitechCenturionHeadset : public LogitechCenturionProtocol {
public:
    static constexpr uint8_t SIDETONE_DEVICE_MAX = 9;
    static constexpr uint8_t SIDETONE_MIC_ID     = 0x01;

    // Playback equalizer (feature 0x020d, function 2): 10 peaking bands, each encoded as
    // <frequency Hz, 16-bit BE> <Q x 32> <gain: dB x 20 + 120, 16-bit BE>. G HUB shows the
    // ranges below: gain -6..+6 dB in 0.05 dB steps, Q 0.031..7.969.
    struct EqBand {
        uint16_t frequency = 0;
        float gain_db      = 0.0f;
        float q_factor     = 0.0f;
    };

    static constexpr size_t EQ_BANDS       = 10;
    static constexpr float EQ_GAIN_MIN     = -6.0f;
    static constexpr float EQ_GAIN_MAX     = 6.0f;
    static constexpr float EQ_GAIN_STEP    = 0.05f;
    static constexpr int EQ_GAIN_ZERO_RAW  = 120;
    static constexpr float EQ_Q_SCALE      = 32.0f;
    static constexpr float EQ_Q_MIN        = 1.0f / EQ_Q_SCALE;
    static constexpr float EQ_Q_MAX        = 255.0f / EQ_Q_SCALE;
    static constexpr float EQ_DEFAULT_Q    = 22.0f / EQ_Q_SCALE; // 0.688 in G HUB
    static constexpr uint16_t EQ_FREQ_MIN  = 20;
    static constexpr uint16_t EQ_FREQ_MAX  = 20000;
    static constexpr size_t EQ_PARAMS_SIZE = 3 + EQ_BANDS * 5;

    using EqBands = std::array<EqBand, EQ_BANDS>;

    // G HUB's flat "Default" preset; custom gains and parametric bands start from it.
    static constexpr EqBands EQ_PRESET_DEFAULT { { { 20, 0.0f, EQ_DEFAULT_Q }, { 50, 0.0f, EQ_DEFAULT_Q },
        { 125, 0.0f, EQ_DEFAULT_Q }, { 250, 0.0f, EQ_DEFAULT_Q }, { 500, 0.0f, EQ_DEFAULT_Q },
        { 1000, 0.0f, EQ_DEFAULT_Q }, { 2500, 0.0f, EQ_DEFAULT_Q }, { 5000, 0.0f, EQ_DEFAULT_Q },
        { 10000, 0.0f, EQ_DEFAULT_Q }, { 20000, 0.0f, EQ_DEFAULT_Q } } };

    struct EqPreset {
        std::string_view name;
        const EqBands* bands = nullptr;
    };

    uint8_t getEqualizerPresetsCount() const override
    {
        return static_cast<uint8_t>(eqPresets().size());
    }

    std::optional<EqualizerPresets> getEqualizerPresets() const override
    {
        EqualizerPresets presets;
        for (const auto& preset : eqPresets()) {
            std::vector<float> gains;
            gains.reserve(EQ_BANDS);
            for (const auto& band : *preset.bands) {
                gains.push_back(band.gain_db);
            }
            presets.presets.push_back({ std::string(preset.name), std::move(gains) });
        }
        return presets;
    }

    std::optional<EqualizerInfo> getEqualizerInfo() const override
    {
        return EqualizerInfo {
            .bands_count    = static_cast<int>(EQ_BANDS),
            .bands_baseline = 0,
            .bands_step     = EQ_GAIN_STEP,
            .bands_min      = static_cast<int>(EQ_GAIN_MIN),
            .bands_max      = static_cast<int>(EQ_GAIN_MAX)
        };
    }

    std::optional<ParametricEqualizerInfo> getParametricEqualizerInfo() const override
    {
        return ParametricEqualizerInfo {
            .bands_count  = static_cast<int>(EQ_BANDS),
            .gain_base    = 0.0f,
            .gain_step    = EQ_GAIN_STEP,
            .gain_min     = EQ_GAIN_MIN,
            .gain_max     = EQ_GAIN_MAX,
            .q_factor_min = EQ_Q_MIN,
            .q_factor_max = EQ_Q_MAX,
            .freq_min     = EQ_FREQ_MIN,
            .freq_max     = EQ_FREQ_MAX,
            .filter_types = B(static_cast<int>(EqualizerFilterType::Peaking))
        };
    }

    Result<BatteryResult> getBattery(hid_device* device_handle) override
    {
        auto start_time = std::chrono::steady_clock::now();

        auto battery = sendCenturionFeatureRequest(
            device_handle,
            static_cast<uint16_t>(CenturionFeature::CenturionBatterySoc),
            0x00);
        if (!battery) {
            return battery.error();
        }

        auto battery_result = parseCenturionBatteryResponse(*battery);
        if (!battery_result) {
            return battery_result.error();
        }

        battery_result->raw_data       = *battery;
        auto end_time                  = std::chrono::steady_clock::now();
        battery_result->query_duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time);
        return *battery_result;
    }

    Result<SidetoneResult> setSidetone(hid_device* device_handle, uint8_t level) override
    {
        // INFO: The original G HUB app does some strange mapping:
        //   0 -   5 -> 0x00 (off)
        //   6 -  16 -> 0x01
        //  17 -  27 -> 0x02
        //  28 -  38 -> 0x03
        //  39 -  49 -> 0x04
        //  50 -  61 -> 0x05
        //  62 -  72 -> 0x06
        //  73 -  83 -> 0x07
        //  84 -  94 -> 0x08
        //  95 - 100 -> 0x09
        uint8_t mapped = map<uint8_t>(level, 0, 128, 0, SIDETONE_DEVICE_MAX);

        if (auto write_result = sendCenturionFeatureRequest(
                device_handle,
                static_cast<uint16_t>(CenturionFeature::HeadsetAudioSidetone),
                0x10,
                std::array<uint8_t, 3> { sidetoneMicId(), 0xFF, mapped });
            !write_result) {
            return write_result.error();
        }

        return SidetoneResult {
            .current_level = level,
            .min_level     = 0,
            .max_level     = 128,
            .device_min    = 0,
            .device_max    = SIDETONE_DEVICE_MAX,
            .is_muted      = mapped == 0,
            .device_level  = mapped,
        };
    }

    Result<SidetoneResult> getSidetone(hid_device* device_handle) override
    {
        auto reply = sendCenturionFeatureRequest(
            device_handle,
            static_cast<uint16_t>(CenturionFeature::HeadsetAudioSidetone),
            0x00);
        if (!reply) {
            return reply.error();
        }
        return parseSidetoneResponse(*reply);
    }

    /**
     * @brief Parse the sidetone read reply: <mic id> <?> <gain?> <level 0-9>.
     *
     * The headset only stores 10 steps, so the read-back level is approximate:
     * setting 64 stores step 4, which reads back as 56.
     */
    static Result<SidetoneResult> parseSidetoneResponse(std::span<const uint8_t> params)
    {
        if (params.size() < 4 || params[3] > SIDETONE_DEVICE_MAX) {
            return DeviceError::protocolError("Unexpected Centurion sidetone reply");
        }

        const uint8_t device_level = params[3];
        return SidetoneResult {
            .current_level = map<uint8_t>(device_level, 0, SIDETONE_DEVICE_MAX, 0, 128),
            .min_level     = 0,
            .max_level     = 128,
            .device_min    = 0,
            .device_max    = SIDETONE_DEVICE_MAX,
            .is_muted      = device_level == 0,
            .device_level  = device_level,
        };
    }

    Result<VoicePromptsResult> setVoicePrompts(hid_device* device_handle, bool enabled) override
    {
        // 1 = spoken prompts, 0 = tones (not silence). The difference is heard on the
        // Bluetooth/LIGHTSPEED switch ("lightspeed" spoken vs a beep); mic mute always beeps.
        if (auto write_result = sendCenturionFeatureRequest(
                device_handle,
                static_cast<uint16_t>(CenturionFeature::HeadsetVoicePrompts),
                0x50,
                std::array<uint8_t, 2> { 0x00, static_cast<uint8_t>(enabled) });
            !write_result) {
            return write_result.error();
        }

        return VoicePromptsResult { .enabled = enabled };
    }

    Result<MicMuteLedBrightnessResult> setMicMuteLedBrightness(hid_device* device_handle, uint8_t brightness) override
    {
        // The LED is either enabled or not. On the G325 it is the main indicator LED, which
        // turns red while the microphone is muted if this is enabled.
        uint8_t mute_led = static_cast<uint8_t>(static_cast<bool>(brightness)); // 0 or 1

        if (auto write_result = sendCenturionFeatureRequest(
                device_handle,
                static_cast<uint16_t>(CenturionFeature::HeadsetMicMuteLed),
                0x20,
                std::array<uint8_t, 1> { mute_led });
            !write_result) {
            return write_result.error();
        }

        return MicMuteLedBrightnessResult {
            .brightness     = mute_led,
            .min_brightness = 0,
            .max_brightness = 1
        };
    }

    Result<EqualizerPresetResult> setEqualizerPreset(hid_device* device_handle, uint8_t preset) override
    {
        const auto presets = eqPresets();
        if (preset >= presets.size()) {
            return DeviceError::invalidParameter(std::format("Device only supports presets 0-{}", presets.size() - 1));
        }

        if (auto write_result = writeEqualizer(device_handle, *presets[preset].bands); !write_result) {
            return write_result.error();
        }

        return EqualizerPresetResult {
            .preset        = preset,
            .total_presets = static_cast<uint8_t>(presets.size())
        };
    }

    Result<EqualizerResult> setEqualizer(hid_device* device_handle, const EqualizerSettings& settings) override
    {
        if (settings.size() != static_cast<int>(EQ_BANDS)) {
            return DeviceError::invalidParameter("Equalizer requires 10 gain values");
        }

        // Custom gains use the Default preset's frequencies and Q.
        EqBands bands = EQ_PRESET_DEFAULT;
        for (size_t i = 0; i < EQ_BANDS; ++i) {
            bands[i].gain_db = settings.bands[i];
            if (auto error = validateEqBand(bands[i])) {
                return *error;
            }
        }

        if (auto write_result = writeEqualizer(device_handle, bands); !write_result) {
            return write_result.error();
        }

        return EqualizerResult {};
    }

    Result<ParametricEqualizerResult> setParametricEqualizer(
        hid_device* device_handle,
        const ParametricEqualizerSettings& settings) override
    {
        if (settings.size() > static_cast<int>(EQ_BANDS)) {
            return DeviceError::invalidParameter("Device only supports up to 10 equalizer bands");
        }

        // Bands that are not given keep the Default preset, so "reset" restores it.
        EqBands bands = EQ_PRESET_DEFAULT;
        for (size_t i = 0; i < settings.bands.size(); ++i) {
            const auto& band = settings.bands[i];
            if (band.type != EqualizerFilterType::Peaking) {
                return DeviceError::invalidParameter("This headset only supports peaking EQ bands");
            }
            if (!std::isfinite(band.frequency) || band.frequency < EQ_FREQ_MIN || band.frequency > EQ_FREQ_MAX) {
                return DeviceError::invalidParameter("Frequency must be between 20 Hz and 20000 Hz");
            }

            bands[i] = EqBand {
                .frequency = static_cast<uint16_t>(std::lround(band.frequency)),
                .gain_db   = band.gain,
                .q_factor  = band.q_factor,
            };
            if (auto error = validateEqBand(bands[i])) {
                return *error;
            }
        }

        if (auto write_result = writeEqualizer(device_handle, bands); !write_result) {
            return write_result.error();
        }

        return ParametricEqualizerResult {};
    }

    /**
     * @brief Encode the equalizer parameters: 00 00 00, then 10 bands of 5 bytes.
     *
     * Gains are rounded to the headset's 0.05 dB steps and Q to steps of 1/32;
     * out-of-range values are clamped.
     */
    static std::vector<uint8_t> buildEqParams(std::span<const EqBand, EQ_BANDS> bands)
    {
        std::vector<uint8_t> params { 0x00, 0x00, 0x00 };
        params.reserve(EQ_PARAMS_SIZE);
        for (const auto& band : bands) {
            const auto q_raw    = std::clamp<long>(std::lround(band.q_factor * EQ_Q_SCALE), 1, 255);
            const auto gain_raw = std::clamp<long>(std::lround(band.gain_db / EQ_GAIN_STEP) + EQ_GAIN_ZERO_RAW,
                0, 2 * EQ_GAIN_ZERO_RAW);
            params.push_back(static_cast<uint8_t>(band.frequency >> 8));
            params.push_back(static_cast<uint8_t>(band.frequency & 0xFF));
            params.push_back(static_cast<uint8_t>(q_raw));
            params.push_back(static_cast<uint8_t>(gain_raw >> 8));
            params.push_back(static_cast<uint8_t>(gain_raw & 0xFF));
        }
        return params;
    }

protected:
    /**
     * @brief The equalizer presets G HUB ships for this headset, in preset-number order.
     */
    virtual std::span<const EqPreset> eqPresets() const = 0;

    /**
     * @brief The microphone ID the sidetone write addresses.
     */
    virtual uint8_t sidetoneMicId() const
    {
        return SIDETONE_MIC_ID;
    }

private:
    static std::optional<DeviceError> validateEqBand(const EqBand& band)
    {
        if (!std::isfinite(band.gain_db) || band.gain_db < EQ_GAIN_MIN || band.gain_db > EQ_GAIN_MAX) {
            return DeviceError::invalidParameter("Gain must be between -6 and +6 dB");
        }
        // Check Q after rounding to the headset's 1/32 steps, so G HUB's displayed limits
        // (0.031 and 7.969) are accepted.
        if (!std::isfinite(band.q_factor) || std::lround(band.q_factor * EQ_Q_SCALE) < 1
            || std::lround(band.q_factor * EQ_Q_SCALE) > 255) {
            return DeviceError::invalidParameter("Q factor must be between 0.031 and 7.969");
        }
        return std::nullopt;
    }

    Result<void> writeEqualizer(hid_device* device_handle, const EqBands& bands) const
    {
        auto write_result = sendCenturionFeatureRequest(
            device_handle,
            static_cast<uint16_t>(CenturionFeature::HeadsetAdvancedParaEQ),
            0x20,
            buildEqParams(bands));
        if (!write_result) {
            return write_result.error();
        }
        return {};
    }
};

} // namespace headsetcontrol::protocols
