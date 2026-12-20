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
 * @brief Logitech G325 LIGHTSPEED (PID 0x0b21)
 *
 * Verified on headset firmware 1.0.2177: Centurion frames use prefix 50 23 on
 * interface 3, and feature indexes are discovered through the dongle's bridge.
 * Battery, sidetone and the playback equalizer use the shared Centurion payloads.
 * Differences found by probing the headset:
 *  - the sidetone write addresses microphone 0x00, not 0x01 (0x01 is rejected);
 *  - auto-sleep is a single byte (minutes), without the two lighting timers;
 *  - the mic mute LED is switched with feature 0x0601 function 2, like the G522's
 *    (the Logitech G app has no switch for it, but the headset obeys the command);
 *  - feature 0x060b has two settings: function 5 chooses voices or tones (the shared
 *    voice prompts command), and function 1 sets how often prompts play (0 = none,
 *    1 = all, 2 = minimal), which has no matching capability and is left alone;
 *  - microphone noise reduction (feature 0x0602) and a volume limiter (feature 0x060d),
 *    both plain on/off switches: function 0 reads <on>, function 1 writes <on>.
 *    Their feature IDs were found by toggling each setting in the Logitech G app and
 *    re-reading the headset's features.
 *
 * The equalizer presets of G HUB for this headset are not known, so there are none.
 */
class LogitechG325Lightspeed : public protocols::LogitechCenturionHeadset {
public:
    static constexpr std::array<uint16_t, 1> SUPPORTED_PRODUCT_IDS { 0x0b21 };
    static constexpr std::array<uint8_t, 2> FRAME_PREFIX { 0x50, 0x23 };
    static constexpr uint8_t G325_SIDETONE_MIC_ID     = 0x00;
    static constexpr uint16_t FEATURE_NOISE_REDUCTION = 0x0602;
    static constexpr uint16_t FEATURE_VOLUME_LIMITER  = 0x060d;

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
        return "Logitech G325 LIGHTSPEED"sv;
    }

    constexpr int getCapabilities() const override
    {
        return B(CAP_SIDETONE) | B(CAP_BATTERY_STATUS) | B(CAP_INACTIVE_TIME) | B(CAP_VOICE_PROMPTS)
            | B(CAP_EQUALIZER) | B(CAP_PARAMETRIC_EQUALIZER) | B(CAP_MICROPHONE_MUTE_LED_BRIGHTNESS)
            | B(CAP_VOLUME_LIMITER) | B(CAP_NOISE_FILTER);
    }

    // Sidetone reads back through getSidetone(); CAP_SIDETONE_STATUS is derived from this.
    constexpr int getReadableCapabilities() const override
    {
        return B(CAP_SIDETONE) | B(CAP_NOISE_FILTER);
    }

    constexpr capability_detail getCapabilityDetail(enum capabilities cap) const override
    {
        switch (cap) {
        case CAP_SIDETONE:
        case CAP_SIDETONE_STATUS:
        case CAP_BATTERY_STATUS:
        case CAP_INACTIVE_TIME:
        case CAP_VOICE_PROMPTS:
        case CAP_EQUALIZER:
        case CAP_PARAMETRIC_EQUALIZER:
        case CAP_MICROPHONE_MUTE_LED_BRIGHTNESS:
        case CAP_VOLUME_LIMITER:
        case CAP_NOISE_FILTER:
            return { .usagepage = 0xffa0, .usageid = 0x0001, .interface_id = 3 };
        default:
            return HIDDevice::getCapabilityDetail(cap);
        }
    }

    Result<InactiveTimeResult> setInactiveTime(hid_device* device_handle, uint8_t minutes) override
    {
        if (auto write_result = sendCenturionFeatureRequest(
                device_handle,
                static_cast<uint16_t>(protocols::CenturionFeature::CenturionAutoSleep),
                0x10,
                std::array<uint8_t, 1> { minutes });
            !write_result) {
            return write_result.error();
        }

        return InactiveTimeResult {
            .minutes     = minutes,
            .min_minutes = 0,
            .max_minutes = 90
        };
    }

    Result<MicMuteLedBrightnessResult> setMicMuteLedBrightness(hid_device* device_handle, uint8_t brightness) override
    {
        // When enabled, the headset's indicator LED turns red while the microphone is muted.
        uint8_t mute_led = static_cast<uint8_t>(static_cast<bool>(brightness)); // 0 or 1

        if (auto write_result = sendCenturionFeatureRequest(
                device_handle,
                static_cast<uint16_t>(protocols::CenturionFeature::HeadsetMicMuteLed),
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

    Result<VolumeLimiterResult> setVolumeLimiter(hid_device* device_handle, bool enabled) override
    {
        if (auto write_result = sendCenturionFeatureRequest(
                device_handle,
                FEATURE_VOLUME_LIMITER,
                0x10,
                std::array<uint8_t, 1> { static_cast<uint8_t>(enabled) });
            !write_result) {
            return write_result.error();
        }

        return VolumeLimiterResult { .enabled = enabled };
    }

    Result<NoiseFilterResult> setNoiseFilter(hid_device* device_handle, uint8_t level) override
    {
        // The headset only switches its microphone noise reduction on or off.
        if (level > 1) {
            return DeviceError::invalidParameter("Noise filter level must be 0 (off) or 1 (on)");
        }

        if (auto write_result = sendCenturionFeatureRequest(
                device_handle,
                FEATURE_NOISE_REDUCTION,
                0x10,
                std::array<uint8_t, 1> { level });
            !write_result) {
            return write_result.error();
        }

        return NoiseFilterResult { .level = level };
    }

    Result<NoiseFilterResult> getNoiseFilter(hid_device* device_handle) override
    {
        auto reply = sendCenturionFeatureRequest(device_handle, FEATURE_NOISE_REDUCTION, 0x00);
        if (!reply) {
            return reply.error();
        }
        if (reply->empty() || (*reply)[0] > 1) {
            return DeviceError::protocolError("Unexpected G325 noise reduction reply");
        }

        return NoiseFilterResult { .level = (*reply)[0] };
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

    // No presets: CAP_EQUALIZER_PRESET is not offered until G HUB's G325 presets are known.
    std::span<const EqPreset> eqPresets() const override
    {
        return {};
    }

    uint8_t sidetoneMicId() const override
    {
        return G325_SIDETONE_MIC_ID;
    }
};

} // namespace headsetcontrol
