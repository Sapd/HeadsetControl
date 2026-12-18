#pragma once

#include "logitech_g522_lightspeed.hpp"
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

using namespace std::string_view_literals;

namespace headsetcontrol {

/**
 * @brief Logitech G325 LIGHTSPEED (PID 0x0b21)
 *
 * Same Centurion framing as the G522 (prefix 0x50 0x23, usage page 0xffa0,
 * interface 3) and the same battery, equalizer, voice prompt and mic mute LED
 * commands. Differences found by probing the headset:
 *  - no lighting feature (0x0621);
 *  - the sidetone write addresses microphone 0x00, not 0x01 (0x01 is rejected);
 *  - auto-sleep is a single byte (minutes), without the two lighting timers;
 *  - microphone noise reduction (feature 0x0602) and a volume limiter (feature 0x060d),
 *    both plain on/off switches: function 0 reads <on>, function 1 writes <on>.
 *    Their feature IDs were found by toggling each setting in the Logitech G app and
 *    re-reading the headset's features.
 */
class LogitechG325Lightspeed : public LogitechG522Lightspeed {
public:
    static constexpr std::array<uint16_t, 1> G325_PRODUCT_IDS { 0x0b21 };
    static constexpr uint8_t G325_SIDETONE_MIC_ID     = 0x00;
    static constexpr uint16_t FEATURE_NOISE_REDUCTION = 0x0602;
    static constexpr uint16_t FEATURE_VOLUME_LIMITER  = 0x060d;

    std::vector<uint16_t> getProductIds() const override
    {
        return { G325_PRODUCT_IDS.begin(), G325_PRODUCT_IDS.end() };
    }

    std::string_view getDeviceName() const override
    {
        return "Logitech G325 LIGHTSPEED"sv;
    }

    constexpr int getCapabilities() const override
    {
        return B(CAP_SIDETONE) | B(CAP_BATTERY_STATUS) | B(CAP_INACTIVE_TIME) | B(CAP_VOICE_PROMPTS)
            | B(CAP_EQUALIZER_PRESET) | B(CAP_EQUALIZER) | B(CAP_PARAMETRIC_EQUALIZER)
            | B(CAP_MICROPHONE_MUTE_LED_BRIGHTNESS) | B(CAP_VOLUME_LIMITER) | B(CAP_NOISE_FILTER);
    }

    constexpr int getReadableCapabilities() const override
    {
        return B(CAP_SIDETONE) | B(CAP_NOISE_FILTER);
    }

    constexpr capability_detail getCapabilityDetail(enum capabilities cap) const override
    {
        switch (cap) {
        case CAP_VOLUME_LIMITER:
        case CAP_NOISE_FILTER:
            return { .usagepage = 0xffa0, .usageid = 0x0001, .interface_id = 3 };
        default:
            return LogitechG522Lightspeed::getCapabilityDetail(cap);
        }
    }

    Result<SidetoneResult> setSidetone(hid_device* device_handle, uint8_t level) override
    {
        uint8_t mapped = map<uint8_t>(level, 0, 128, 0, SIDETONE_DEVICE_MAX);

        if (auto write_result = sendCenturionFeatureRequest(
                device_handle,
                static_cast<uint16_t>(protocols::CenturionFeature::HeadsetAudioSidetone),
                0x10,
                std::array<uint8_t, 3> { G325_SIDETONE_MIC_ID, 0xFF, mapped });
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
};

} // namespace headsetcontrol
