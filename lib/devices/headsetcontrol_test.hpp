#pragma once

#include "../result_types.hpp"
#include "device_utils.hpp"
#include "hid_device.hpp"
#include <array>
#include <string_view>

using namespace std::string_view_literals;

// External variable for test profile (defined in main.cpp)
extern int test_profile;

namespace headsetcontrol {

/**
 * @brief HeadsetControl Test Device
 *
 * A synthetic device that implements ALL capabilities for testing purposes.
 * Uses vendor ID 0xF00B, product ID 0xA00C.
 *
 * Supports multiple test profiles (0-12) to simulate different scenarios:
 * - Profile 0: Normal operation
 * - Profile 1: Error conditions
 * - Profile 2: Charging state
 * - Profile 3: Different battery level
 * - Profile 4: Unavailable battery
 * - Profile 5: Timeout conditions
 * - Profile 6: Full battery; headset volume settable but not readable
 * - Profile 7: Low battery
 * - Profile 8: Charging, level not yet reported
 * - Profile 9: Battery only, no sidetone
 * - Profile 10: Limited capabilities (sidetone, lights, battery only)
 * - Profile 11: Custom equalizer curve active (EQUALIZER_PRESET_CUSTOM)
 * - Profile 12: Inactive time disabled (0 minutes / never)
 */
class HeadsetControlTest : public HIDDevice {
public:
    static constexpr std::array<uint16_t, 1> SUPPORTED_PRODUCT_IDS {
        0xA00C // Test device
    };

    static constexpr int TESTBYTES_SEND = 32;

    static constexpr int EQUALIZER_BANDS      = 10;
    static constexpr float EQUALIZER_BAND_MIN = -10.0f;
    static constexpr float EQUALIZER_BAND_MAX = 10.0f;

    constexpr uint16_t getVendorId() const override
    {
        return 0xF00B; // Test device
    }

    std::vector<uint16_t> getProductIds() const override
    {
        return { SUPPORTED_PRODUCT_IDS.begin(), SUPPORTED_PRODUCT_IDS.end() };
    }

    std::string_view getDeviceName() const override
    {
        return "HeadsetControl Test device"sv;
    }

    int getCapabilities() const override
    {
        // The driver still declares Levels, but this profile lacks sidetone.
        if (test_profile == 9) {
            return B(CAP_BATTERY_STATUS);
        }

        // Profile 10 has limited capabilities
        if (test_profile == 10) {
            return B(CAP_SIDETONE) | B(CAP_LIGHTS) | B(CAP_BATTERY_STATUS);
        }

        // Full capabilities for all other profiles
        return B(CAP_SIDETONE) | B(CAP_BATTERY_STATUS) | B(CAP_NOTIFICATION_SOUND)
            | B(CAP_LIGHTS) | B(CAP_INACTIVE_TIME) | B(CAP_CHATMIX_STATUS)
            | B(CAP_VOICE_PROMPTS) | B(CAP_ROTATE_TO_MUTE) | B(CAP_EQUALIZER_PRESET)
            | B(CAP_EQUALIZER) | B(CAP_PARAMETRIC_EQUALIZER)
            | B(CAP_MICROPHONE_MUTE_LED_BRIGHTNESS) | B(CAP_MICROPHONE_VOLUME)
            | B(CAP_VOLUME_LIMITER) | B(CAP_BT_WHEN_POWERED_ON) | B(CAP_BT_CALL_VOLUME)
            | B(CAP_NOISE_FILTER) | B(CAP_ANC) | B(CAP_ANC_STARTUP_MODE)
            | B(CAP_ANC_BUTTON_MODES) | B(CAP_MICROPHONE_ATTACHMENT_STATUS) | B(CAP_MICROPHONE_MUTE_STATUS)
            | B(CAP_HEADSET_VOLUME) | B(CAP_LIGHT_COLOR);
    }

    constexpr SidetoneMode getSidetoneMode() const override
    {
        return SidetoneMode::Levels;
    }

    int getReadableCapabilities() const override
    {
        if (test_profile == 9 || test_profile == 10) {
            return 0;
        }

        // Profile 6 keeps CAP_HEADSET_VOLUME, CAP_EQUALIZER_PRESET and
        // CAP_NOISE_FILTER settable but not readable
        if (test_profile == 6) {
            return B(CAP_SIDETONE);
        }

        // CAP_SIDETONE here also reports CAP_SIDETONE_STATUS
        return B(CAP_SIDETONE) | B(CAP_HEADSET_VOLUME) | B(CAP_EQUALIZER_PRESET) | B(CAP_NOISE_FILTER)
            | B(CAP_MICROPHONE_VOLUME) | B(CAP_VOLUME_LIMITER)
            | B(CAP_INACTIVE_TIME) | B(CAP_MICROPHONE_MUTE_LED_BRIGHTNESS);
    }

    std::optional<EqualizerInfo> getEqualizerInfo() const override
    {
        return EqualizerInfo {
            .bands_count    = 10,
            .bands_baseline = 0,
            .bands_step     = 0.5f,
            .bands_min      = -12,
            .bands_max      = 12
        };
    }

    std::optional<ParametricEqualizerInfo> getParametricEqualizerInfo() const override
    {
        return ParametricEqualizerInfo {
            .bands_count  = 10,
            .gain_base    = 0.0f,
            .gain_step    = 0.5f,
            .gain_min     = -12.0f,
            .gain_max     = 12.0f,
            .q_factor_min = 0.5f,
            .q_factor_max = 10.0f,
            .freq_min     = 20,
            .freq_max     = 20000,
            .filter_types = B(static_cast<int>(EqualizerFilterType::LowShelf))
                | B(static_cast<int>(EqualizerFilterType::Peaking))
                | B(static_cast<int>(EqualizerFilterType::HighShelf))
        };
    }

    uint8_t getEqualizerPresetsCount() const override
    {
        return 4;
    }

    std::optional<EqualizerPresets> getEqualizerPresets() const override
    {
        EqualizerPresets presets;
        presets.presets = {
            { "Flat", { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
            { "Bass Boost", { 6.0f, 4.0f, 2.0f, 0, 0, 0, 0, 0, 0, 0 } },
            { "Treble Boost", { 0, 0, 0, 0, 0, 0, 2.0f, 4.0f, 6.0f, 6.0f } },
            { "V-Shape", { 4.0f, 2.0f, 0, -2.0f, -2.0f, -2.0f, 0, 2.0f, 4.0f, 4.0f } }
        };
        return presets;
    }

    // Rich Results V2 API
    Result<BatteryResult> getBattery([[maybe_unused]] hid_device* device_handle) override
    {

        BatteryResult result {};

        switch (test_profile) {
        case 0: // Normal battery with extended info
            result.level_percent     = 42;
            result.status            = BATTERY_AVAILABLE;
            result.voltage_mv        = 3650; // Typical lithium-ion voltage
            result.time_to_empty_min = (42 * 720) / 100; // ~5 hours remaining
            break;
        case 1:
            return DeviceError::hidError("Test error condition");
        case 2: // Charging with time to full
            result.level_percent    = 50;
            result.status           = BATTERY_CHARGING;
            result.voltage_mv       = 3800; // Charging voltage
            result.time_to_full_min = ((100 - 50) * 120) / 100; // ~60 min to full
            break;
        case 3: // Battery without extended info (legacy behavior)
            result.level_percent = 64;
            result.status        = BATTERY_AVAILABLE;
            // No optional fields populated
            break;
        case 4:
            return DeviceError::deviceOffline("Test unavailable");
        case 5:
            return DeviceError::timeout("Test timeout");
        case 6: // Full battery
            result.level_percent     = 100;
            result.status            = BATTERY_AVAILABLE;
            result.voltage_mv        = 4200; // Full charge voltage
            result.time_to_empty_min = 720; // ~12 hours at full
            break;
        case 7: // Low battery
            result.level_percent     = 10;
            result.status            = BATTERY_AVAILABLE;
            result.voltage_mv        = 3400; // Low voltage
            result.time_to_empty_min = 72; // ~1.2 hours remaining
            break;
        case 8: // Charging before the headset has reported a level
            result.level_percent = -1;
            result.status        = BATTERY_CHARGING;
            break;
        default:
            result.level_percent = 42;
            result.status        = BATTERY_AVAILABLE;
            break;
        }

        return result;
    }

    Result<SidetoneResult> setSidetone([[maybe_unused]] hid_device* device_handle, uint8_t level) override
    {

        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return SidetoneResult {
            .current_level = level,
            .min_level     = 0,
            .max_level     = 128
        };
    }

    Result<SidetoneResult> getSidetone([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return SidetoneResult {
            .current_level = 85,
            .min_level     = 0,
            .max_level     = 128,
            .device_min    = 0,
            .device_max    = 3,
            .device_level  = 2,
            .level_name    = "Medium"
        };
    }

    Result<LightsResult> setLights([[maybe_unused]] hid_device* device_handle, bool on) override
    {
        return LightsResult { .enabled = on };
    }

    Result<LightColorResult> setLightColor([[maybe_unused]] hid_device* device_handle,
        const LightColorSettings& color) override
    {
        return LightColorResult { .color = color };
    }

    Result<InactiveTimeResult> setInactiveTime([[maybe_unused]] hid_device* device_handle, uint8_t minutes) override
    {
        return InactiveTimeResult {
            .minutes     = minutes,
            .min_minutes = 0,
            .max_minutes = 90
        };
    }

    Result<InactiveTimeResult> getInactiveTime([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }
        if (test_profile == 12) {
            return InactiveTimeResult {
                .minutes     = 0,
                .min_minutes = 0,
                .max_minutes = 90
            };
        }

        return InactiveTimeResult {
            .minutes     = 30,
            .min_minutes = 0,
            .max_minutes = 90
        };
    }

    Result<VoicePromptsResult> setVoicePrompts([[maybe_unused]] hid_device* device_handle, bool enabled) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return VoicePromptsResult { .enabled = enabled };
    }

    Result<RotateToMuteResult> setRotateToMute([[maybe_unused]] hid_device* device_handle, bool enabled) override
    {
        return RotateToMuteResult { .enabled = enabled };
    }

    Result<MicVolumeResult> setMicVolume([[maybe_unused]] hid_device* device_handle, uint8_t volume) override
    {
        return MicVolumeResult { .volume = volume, .min_volume = 0, .max_volume = 128 };
    }

    Result<MicVolumeResult> getMicVolume([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return MicVolumeResult { .volume = 72, .min_volume = 0, .max_volume = 128 };
    }

    Result<MicMuteLedBrightnessResult> setMicMuteLedBrightness([[maybe_unused]] hid_device* device_handle, uint8_t brightness) override
    {
        return MicMuteLedBrightnessResult { .brightness = brightness, .min_brightness = 0, .max_brightness = 100 };
    }

    Result<MicMuteLedBrightnessResult> getMicMuteLedBrightness([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return MicMuteLedBrightnessResult { .brightness = 1, .min_brightness = 0, .max_brightness = 3 };
    }

    Result<VolumeLimiterResult> setVolumeLimiter([[maybe_unused]] hid_device* device_handle, bool enabled) override
    {
        return VolumeLimiterResult { .enabled = enabled };
    }

    Result<VolumeLimiterResult> getVolumeLimiter([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return VolumeLimiterResult { .enabled = true };
    }

    Result<BluetoothWhenPoweredOnResult> setBluetoothWhenPoweredOn([[maybe_unused]] hid_device* device_handle, bool enabled) override
    {
        return BluetoothWhenPoweredOnResult { .enabled = enabled };
    }

    Result<BluetoothCallVolumeResult> setBluetoothCallVolume([[maybe_unused]] hid_device* device_handle, uint8_t volume) override
    {
        return BluetoothCallVolumeResult { .volume = volume, .min_volume = 0, .max_volume = 100 };
    }

    Result<NoiseFilterResult> setNoiseFilter([[maybe_unused]] hid_device* device_handle, uint8_t level) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return NoiseFilterResult { .level = level };
    }

    Result<NoiseFilterResult> getNoiseFilter([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return NoiseFilterResult { .level = 1 };
    }

    Result<AncResult> setAnc([[maybe_unused]] hid_device* device_handle, uint8_t mode) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return AncResult { .mode = mode };
    }

    Result<AncStartupModeResult> setAncStartupMode([[maybe_unused]] hid_device* device_handle, uint8_t mode) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return AncStartupModeResult { .mode = mode };
    }

    Result<AncButtonModesResult> setAncButtonModes(
        [[maybe_unused]] hid_device* device_handle, const AncButtonModes& modes) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }
        if (!modes.any()) {
            return DeviceError::invalidParameter("At least one ANC button mode must be enabled");
        }

        return AncButtonModesResult {
            .off     = modes.off,
            .anc     = modes.anc,
            .ambient = modes.ambient,
        };
    }

    Result<MicAttachmentStatusResult> getMicAttachmentStatus([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return MicAttachmentStatusResult { .attached = true };
    }

    Result<MicMuteStatusResult> getMicMuteStatus([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return MicMuteStatusResult { .muted = false };
    }

    Result<HeadsetVolumeResult> setHeadsetVolume([[maybe_unused]] hid_device* device_handle, uint8_t volume) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return HeadsetVolumeResult {
            .volume        = volume,
            .min_volume    = 0,
            .max_volume    = 128,
            .device_min    = 0,
            .device_max    = 21,
            .device_volume = mapSidetoneToDiscrete<22>(volume)
        };
    }

    Result<HeadsetVolumeResult> getHeadsetVolume([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        constexpr uint8_t device_volume = 15;
        return HeadsetVolumeResult {
            .volume        = mapDiscreteToSidetone<22>(device_volume),
            .min_volume    = 0,
            .max_volume    = 128,
            .device_min    = 0,
            .device_max    = 21,
            .device_volume = device_volume
        };
    }

    Result<NotificationSoundResult> notificationSound([[maybe_unused]] hid_device* device_handle, uint8_t sound_id) override
    {
        return NotificationSoundResult { .sound_id = sound_id };
    }

    Result<ChatmixResult> getChatmix([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return ChatmixResult {
            .level               = 64, // 50% game, 50% chat
            .game_volume_percent = 50,
            .chat_volume_percent = 50
        };
    }

    Result<EqualizerPresetResult> setEqualizerPreset([[maybe_unused]] hid_device* device_handle, uint8_t preset) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return EqualizerPresetResult { .preset = preset };
    }

    Result<EqualizerPresetResult> getEqualizerPreset([[maybe_unused]] hid_device* device_handle) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }
        if (test_profile == 11) {
            return EqualizerPresetResult { .preset = EQUALIZER_PRESET_CUSTOM, .total_presets = 4 };
        }

        return EqualizerPresetResult { .preset = 2, .total_presets = 4 };
    }

    Result<EqualizerResult> setEqualizer([[maybe_unused]] hid_device* device_handle, [[maybe_unused]] const EqualizerSettings& settings) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return EqualizerResult {}; // Empty struct - presence indicates success
    }

    Result<ParametricEqualizerResult> setParametricEqualizer([[maybe_unused]] hid_device* device_handle, [[maybe_unused]] const ParametricEqualizerSettings& settings) override
    {
        if (test_profile == 1) {
            return DeviceError::hidError("Test error condition");
        }

        return ParametricEqualizerResult {}; // Empty struct - presence indicates success
    }
};
} // namespace headsetcontrol
