#pragma once

#include "device.hpp"
#include "protocols/logitech_centurion_headset.hpp"
#include "result_types.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

using namespace std::string_view_literals;

namespace headsetcontrol {

/**
 * @brief Logitech G522 LIGHTSPEED (PID 0x0b18)
 *
 * The G522 speaks the Logitech Centurion protocol on usage page 0xffa0, like the
 * G PRO X 2 LIGHTSPEED, but its frames start with 0x50 0x23 instead of 0x51.
 * Feature indexes are discovered at runtime through the dongle's bridge.
 */
class LogitechG522Lightspeed : public protocols::LogitechCenturionHeadset {
public:
    static constexpr std::array<uint16_t, 1> SUPPORTED_PRODUCT_IDS { 0x0b18 };
    static constexpr std::array<uint8_t, 2> FRAME_PREFIX { 0x50, 0x23 };

    // Lighting effect parameters (feature 0x0621, function 3): zone 00 00, effect, effect data.
    // "On" is G HUB's default look: two-zone effect 04, zone 1 Logitech blue 00b8fc,
    // zone 2 magenta ff00ab, brightness 100. "Off" is the fixed effect 00 with color 000000.
    static constexpr std::array<uint8_t, 10> LIGHTS_ON_PARAMS { 0x00, 0x00, 0x04, 0x00, 0xb8, 0xfc, 0xff, 0x00, 0xab, 0x64 };
    static constexpr std::array<uint8_t, 10> LIGHTS_OFF_PARAMS {};

    // G HUB's built-in presets, as G HUB displays them.
    static constexpr EqBands EQ_PRESET_BASS_BOOST { { { 20, 3.0f, EQ_DEFAULT_Q }, { 50, 2.5f, EQ_DEFAULT_Q },
        { 125, 1.75f, EQ_DEFAULT_Q }, { 250, 1.0f, 1.0f }, { 500, 0.0f, EQ_DEFAULT_Q },
        { 1000, 0.0f, EQ_DEFAULT_Q }, { 2500, 0.0f, EQ_DEFAULT_Q }, { 5000, 0.0f, EQ_DEFAULT_Q },
        { 10000, 0.0f, EQ_DEFAULT_Q }, { 20000, 0.0f, EQ_DEFAULT_Q } } };
    static constexpr EqBands EQ_PRESET_GAMING { { { 20, 0.0f, EQ_DEFAULT_Q }, { 50, 0.0f, EQ_DEFAULT_Q },
        { 250, 0.5f, EQ_DEFAULT_Q }, { 400, 0.5f, EQ_DEFAULT_Q }, { 800, 0.75f, EQ_DEFAULT_Q },
        { 1500, 1.0f, EQ_DEFAULT_Q }, { 2500, 1.25f, EQ_DEFAULT_Q }, { 5000, 1.5f, EQ_DEFAULT_Q },
        { 10000, 1.75f, EQ_DEFAULT_Q }, { 19000, 2.75f, EQ_DEFAULT_Q } } };
    static constexpr EqBands EQ_PRESET_GAMING_FPS { { { 20, 0.0f, EQ_DEFAULT_Q }, { 50, 0.0f, EQ_DEFAULT_Q },
        { 125, 0.0f, EQ_DEFAULT_Q }, { 400, -1.0f, EQ_DEFAULT_Q }, { 800, -1.0f, EQ_DEFAULT_Q },
        { 1250, 3.75f, 2.0f }, { 2500, 4.5f, 1.0f }, { 5000, 1.75f, EQ_DEFAULT_Q },
        { 10000, 1.5f, EQ_DEFAULT_Q }, { 19000, 1.5f, EQ_DEFAULT_Q } } };
    static constexpr EqBands EQ_PRESET_MEDIA { { { 20, 4.0f, EQ_DEFAULT_Q }, { 50, 3.0f, EQ_DEFAULT_Q },
        { 125, 2.0f, EQ_DEFAULT_Q }, { 250, -0.5f, EQ_DEFAULT_Q }, { 500, -0.5f, EQ_DEFAULT_Q },
        { 1000, 1.0f, EQ_DEFAULT_Q }, { 2500, 2.0f, EQ_DEFAULT_Q }, { 5000, 1.5f, EQ_DEFAULT_Q },
        { 10000, 0.5f, EQ_DEFAULT_Q }, { 20000, -0.5f, EQ_DEFAULT_Q } } };

    static constexpr std::array<EqPreset, 5> EQ_PRESETS { {
        { "Default"sv, &EQ_PRESET_DEFAULT },
        { "Bass Boost"sv, &EQ_PRESET_BASS_BOOST },
        { "Gaming"sv, &EQ_PRESET_GAMING },
        { "Gaming - FPS"sv, &EQ_PRESET_GAMING_FPS },
        { "Media"sv, &EQ_PRESET_MEDIA },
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
        return "Logitech G522 LIGHTSPEED"sv;
    }

    constexpr int getCapabilities() const override
    {
        return B(CAP_SIDETONE) | B(CAP_BATTERY_STATUS) | B(CAP_LIGHTS) | B(CAP_INACTIVE_TIME) | B(CAP_VOICE_PROMPTS)
            | B(CAP_EQUALIZER_PRESET) | B(CAP_EQUALIZER) | B(CAP_PARAMETRIC_EQUALIZER)
            | B(CAP_MICROPHONE_MUTE_LED_BRIGHTNESS) | B(CAP_SIDETONE_STATUS);
    }

    constexpr capability_detail getCapabilityDetail(enum capabilities cap) const override
    {
        switch (cap) {
        case CAP_BATTERY_STATUS:
        case CAP_SIDETONE:
        case CAP_SIDETONE_STATUS:
        case CAP_LIGHTS:
        case CAP_INACTIVE_TIME:
        case CAP_VOICE_PROMPTS:
        case CAP_EQUALIZER_PRESET:
        case CAP_EQUALIZER:
        case CAP_PARAMETRIC_EQUALIZER:
        case CAP_MICROPHONE_MUTE_LED_BRIGHTNESS:
            return { .usagepage = 0xffa0, .usageid = 0x0001, .interface_id = 3 };
        default:
            return HIDDevice::getCapabilityDetail(cap);
        }
    }

    Result<LightsResult> setLights(hid_device* device_handle, bool on) override
    {
        // The headset has no separate on/off switch for its lighting: "off" writes a black
        // fixed color, and "on" restores G HUB's default look rather than the previous one.
        if (auto write_result = sendCenturionFeatureRequest(
                device_handle,
                static_cast<uint16_t>(protocols::CenturionFeature::HeadsetLighting),
                0x30,
                on ? LIGHTS_ON_PARAMS : LIGHTS_OFF_PARAMS);
            !write_result) {
            return write_result.error();
        }

        return LightsResult { .enabled = on };
    }

    Result<MicMuteLedBrightnessResult> setMicMuteLedBrightness(hid_device* device_handle, uint8_t brightness) override
    {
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
