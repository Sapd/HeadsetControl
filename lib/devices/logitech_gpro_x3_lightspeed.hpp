#pragma once

#include "protocols/logitech_centurion_headset.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

using namespace std::string_view_literals;

namespace headsetcontrol {

/**
 * @brief Logitech G PRO X 3 LIGHTSPEED (receiver PID 0x0b45).
 *
 * Verified on USB device revision 1.02, headset firmware 1.0.2843: Centurion frames
 * use prefix 50 23 on interface 3. Feature indexes are discovered through the receiver
 * bridge. Sidetone, voice prompts and the playback equalizer send the same payloads as
 * the G522 (captured from G HUB); the equalizer presets are the PRO X 3 ones. The noise
 * filter is the noise gate of Blue VO!CE, the headset's microphone processing.
 */
class LogitechGProX3Lightspeed : public protocols::LogitechCenturionHeadset {
public:
    static constexpr std::array<uint16_t, 1> SUPPORTED_PRODUCT_IDS { 0x0b45 };
    static constexpr std::array<uint8_t, 2> FRAME_PREFIX { 0x50, 0x23 };

    // Microphone input gain (feature 0x0611, function 2): one signed byte in dB.
    // G HUB's "Input gain" slider goes from -12 to +15 dB in 1 dB steps.
    static constexpr int MIC_GAIN_MIN_DB = -12;
    static constexpr int MIC_GAIN_MAX_DB = 15;

    // G HUB's built-in presets for this headset, captured from G HUB.
    static constexpr EqBands EQ_PRESET_BASS_BOOST { { { 20, 6.0f, EQ_DEFAULT_Q }, { 40, 2.5f, EQ_DEFAULT_Q },
        { 80, 4.0f, EQ_DEFAULT_Q }, { 250, 0.0f, EQ_DEFAULT_Q }, { 500, 0.0f, EQ_DEFAULT_Q },
        { 1000, 0.0f, EQ_DEFAULT_Q }, { 2500, 0.0f, EQ_DEFAULT_Q }, { 5000, 0.0f, EQ_DEFAULT_Q },
        { 10000, 0.0f, EQ_DEFAULT_Q }, { 20000, 0.0f, EQ_DEFAULT_Q } } };
    static constexpr EqBands EQ_PRESET_DETAILED { { { 20, -6.0f, 3.0f / EQ_Q_SCALE },
        { 50, -3.5f, 19.0f / EQ_Q_SCALE }, { 550, 5.0f, 64.0f / EQ_Q_SCALE }, { 750, -5.5f, 12.0f / EQ_Q_SCALE },
        { 2450, 3.0f, 64.0f / EQ_Q_SCALE }, { 2500, 6.0f, 48.0f / EQ_Q_SCALE }, { 3100, -4.0f, 96.0f / EQ_Q_SCALE },
        { 5000, -3.5f, EQ_DEFAULT_Q }, { 5850, -5.0f, 96.0f / EQ_Q_SCALE }, { 10000, 6.0f, 16.0f / EQ_Q_SCALE } } };
    static constexpr EqBands EQ_PRESET_MEDIA { { { 20, 4.0f, EQ_DEFAULT_Q }, { 50, 3.0f, EQ_DEFAULT_Q },
        { 125, 2.0f, EQ_DEFAULT_Q }, { 250, -0.5f, EQ_DEFAULT_Q }, { 500, -0.5f, EQ_DEFAULT_Q },
        { 1000, 1.0f, EQ_DEFAULT_Q }, { 2500, 2.0f, EQ_DEFAULT_Q }, { 5000, 1.5f, EQ_DEFAULT_Q },
        { 10000, 0.5f, EQ_DEFAULT_Q }, { 20000, -0.5f, EQ_DEFAULT_Q } } };
    static constexpr EqBands EQ_PRESET_NEUTRAL { { { 20, -5.0f, 3.0f / EQ_Q_SCALE },
        { 20, -5.0f, 3.0f / EQ_Q_SCALE }, { 38, 3.5f, 40.0f / EQ_Q_SCALE }, { 75, 3.0f, 32.0f / EQ_Q_SCALE },
        { 180, -1.0f, 32.0f / EQ_Q_SCALE }, { 300, 1.0f, 32.0f / EQ_Q_SCALE }, { 700, -1.0f, 64.0f / EQ_Q_SCALE },
        { 2400, -3.0f, 160.0f / EQ_Q_SCALE }, { 2475, 4.5f, 80.0f / EQ_Q_SCALE }, { 20000, 0.0f, EQ_DEFAULT_Q } } };
    static constexpr EqBands EQ_PRESET_TOURNAMENT { { { 20, -6.0f, 3.0f / EQ_Q_SCALE },
        { 20, -5.0f, 32.0f / EQ_Q_SCALE }, { 160, 3.0f, 64.0f / EQ_Q_SCALE }, { 250, -6.0f, 96.0f / EQ_Q_SCALE },
        { 350, -6.0f, 64.0f / EQ_Q_SCALE }, { 1100, -6.0f, 32.0f / EQ_Q_SCALE }, { 2400, 2.0f, 96.0f / EQ_Q_SCALE },
        { 3800, -6.0f, 80.0f / EQ_Q_SCALE }, { 4000, -6.0f, 128.0f / EQ_Q_SCALE },
        { 5000, 5.0f, 160.0f / EQ_Q_SCALE } } };

    static constexpr std::array<EqPreset, 6> EQ_PRESETS { {
        { "Default"sv, &EQ_PRESET_DEFAULT },
        { "Bass Boost"sv, &EQ_PRESET_BASS_BOOST },
        { "Detailed"sv, &EQ_PRESET_DETAILED },
        { "Media"sv, &EQ_PRESET_MEDIA },
        { "Neutral"sv, &EQ_PRESET_NEUTRAL },
        { "Tournament"sv, &EQ_PRESET_TOURNAMENT },
    } };

    constexpr uint16_t getVendorId() const override
    {
        return VENDOR_LOGITECH;
    }

    std::vector<uint16_t> getProductIds() const override
    {
        return { SUPPORTED_PRODUCT_IDS.begin(), SUPPORTED_PRODUCT_IDS.end() };
    }

    std::string_view getDeviceName() const override
    {
        return "Logitech G PRO X 3 LIGHTSPEED"sv;
    }

    constexpr int getCapabilities() const override
    {
        return B(CAP_BATTERY_STATUS) | B(CAP_INACTIVE_TIME) | B(CAP_SIDETONE) | B(CAP_VOICE_PROMPTS)
            | B(CAP_EQUALIZER_PRESET) | B(CAP_EQUALIZER) | B(CAP_PARAMETRIC_EQUALIZER) | B(CAP_MICROPHONE_VOLUME)
            | B(CAP_NOISE_FILTER);
    }

    // Sidetone reads back through getSidetone(); CAP_SIDETONE_STATUS is derived from this.
    constexpr int getReadableCapabilities() const override
    {
        return B(CAP_SIDETONE) | B(CAP_NOISE_FILTER);
    }

    constexpr capability_detail getCapabilityDetail(enum capabilities cap) const override
    {
        switch (cap) {
        case CAP_BATTERY_STATUS:
        case CAP_INACTIVE_TIME:
        case CAP_SIDETONE:
        case CAP_SIDETONE_STATUS:
        case CAP_VOICE_PROMPTS:
        case CAP_EQUALIZER_PRESET:
        case CAP_EQUALIZER:
        case CAP_PARAMETRIC_EQUALIZER:
        case CAP_MICROPHONE_VOLUME:
        case CAP_NOISE_FILTER:
            return { .usagepage = 0xffa0, .usageid = 0x0001, .interface_id = 3 };
        default:
            return HIDDevice::getCapabilityDetail(cap);
        }
    }

    Result<MicVolumeResult> setMicVolume(hid_device* device_handle, uint8_t volume) override
    {
        if (auto write_result = sendCenturionFeatureRequest(
                device_handle,
                static_cast<uint16_t>(protocols::CenturionFeature::HeadsetMicGain),
                0x20,
                std::array<uint8_t, 1> { micGainByte(volume) });
            !write_result) {
            return write_result.error();
        }

        return MicVolumeResult { .volume = volume, .min_volume = 0, .max_volume = 128 };
    }

    /**
     * @brief Switch the Blue VO!CE noise gate on or off.
     *
     * While the Blue VO!CE master switch is off, the headset rejects writes to the gate and
     * reports it as off, so turning the gate on sets the switch first. The headset remembers
     * which blocks were enabled, so others left on by G HUB then become active too. Turning
     * the gate off leaves the switch alone, and writes nothing if the gate is already off.
     * The gate parameters stored in the headset are not changed.
     */
    Result<NoiseFilterResult> setNoiseFilter(hid_device* device_handle, uint8_t level) override
    {
        if (level > 1) {
            return DeviceError::invalidParameter("Noise filter level must be 0 (off) or 1 (on)");
        }

        if (level == 1) {
            if (auto master = sendCenturionFeatureRequest(
                    device_handle,
                    static_cast<uint16_t>(protocols::CenturionFeature::BlueVoice),
                    0x10,
                    std::array<uint8_t, 1> { 0x01 });
                !master) {
                return master.error();
            }
        } else if (auto current = getNoiseFilter(device_handle); !current || current->level == 0) {
            return current;
        }

        if (auto gate = sendCenturionFeatureRequest(
                device_handle,
                static_cast<uint16_t>(protocols::CenturionFeature::BlueVoiceNoiseGate),
                0x00,
                std::array<uint8_t, 1> { level });
            !gate) {
            return gate.error();
        }

        return NoiseFilterResult { .level = level };
    }

    Result<NoiseFilterResult> getNoiseFilter(hid_device* device_handle) override
    {
        auto reply = sendCenturionFeatureRequest(
            device_handle,
            static_cast<uint16_t>(protocols::CenturionFeature::BlueVoiceNoiseGate),
            0x10);
        if (!reply) {
            return reply.error();
        }
        if (reply->empty() || (*reply)[0] > 1) {
            return DeviceError::protocolError("Unexpected Blue VO!CE noise gate reply");
        }

        return NoiseFilterResult { .level = (*reply)[0] };
    }

    /**
     * @brief Map the 0-128 microphone volume to G HUB's -12..+15 dB input gain, as a signed byte.
     */
    static constexpr uint8_t micGainByte(uint8_t volume)
    {
        const int clamped = volume > 128 ? 128 : volume;
        const int span_db = MIC_GAIN_MAX_DB - MIC_GAIN_MIN_DB;
        const int gain_db = MIC_GAIN_MIN_DB + (clamped * span_db + 64) / 128;
        return static_cast<uint8_t>(static_cast<int8_t>(gain_db));
    }

protected:
    std::span<const uint8_t> centurionFramePrefix() const override
    {
        return FRAME_PREFIX;
    }

    protocols::CenturionOptions centurionOptions() const override
    {
        return {
            .exact_direct_length      = true,
            .detect_connection_events = true,
            .probe_offline_on_timeout = true,
            .lookup_features_by_id    = true,
        };
    }

    std::span<const EqPreset> eqPresets() const override
    {
        return EQ_PRESETS;
    }
};

} // namespace headsetcontrol
