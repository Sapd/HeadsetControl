#pragma once

#include "../result_types.hpp"
#include "../utility.hpp"
#include "corsair_device.hpp"
#include <array>
#include <chrono>
#include <string_view>
#include <thread>

using namespace std::string_view_literals;

namespace headsetcontrol {

/**
 * @brief Corsair Void family with RICH RESULT TYPES
 *
 * This implementation extracts ALL possible data from HID packets:
 * - Battery percentage (0-100%)
 * - Microphone status (up/down via bit 7)
 * - Charging status
 * - Device status (connected/disconnected)
 * - Query timing
 * - Raw packet data for debugging
 */
class CorsairVoidRich : public CorsairDevice {
public:
    static constexpr uint16_t PID_HS70_WIRELESS = 0x0a38;
    static constexpr uint16_t PID_HS70_PRO      = 0x0a4f;

    static constexpr std::array<uint16_t, 18> SUPPORTED_PRODUCT_IDS {
        0x1b1c, 0x1b27, 0x0a14, 0x0a16, 0x0a17, 0x0a1d, 0x0a1a,
        0x1b2a, 0x1b23, 0x1b29, 0x0a55, 0x0a51, 0x0a52, 0x0a38,
        0x0a4f, 0x0a2b, 0x0a75, 0x0a56
    };

    std::vector<uint16_t> getProductIds() const override
    {
        return { SUPPORTED_PRODUCT_IDS.begin(), SUPPORTED_PRODUCT_IDS.end() };
    }

    std::string_view getDeviceName() const override
    {
        return "Corsair Headset Device"sv;
    }

    constexpr int getCapabilities() const override
    {
        return B(CAP_SIDETONE) | B(CAP_BATTERY_STATUS) | B(CAP_NOTIFICATION_SOUND) | B(CAP_LIGHTS)
            | B(CAP_MICROPHONE_MUTE_STATUS);
    }

    constexpr capability_detail getCapabilityDetail(enum capabilities cap) const override
    {
        switch (cap) {
        case CAP_SIDETONE:
            return { .usagepage = 0xff00, .usageid = 0x1, .interface_id = 0 };
        case CAP_BATTERY_STATUS:
        case CAP_MICROPHONE_MUTE_STATUS:
            return { .usagepage = 0xffc5, .usageid = 0x1, .interface_id = 3 };
        case CAP_NOTIFICATION_SOUND:
            return { .usagepage = 0xffc5, .usageid = 0x1, .interface_id = 3 };
        case CAP_LIGHTS:
            return { .usagepage = 0xffc5, .usageid = 0x1, .interface_id = 3 };
        default:
            return HIDDevice::getCapabilityDetail(cap);
        }
    }

    // ========================================================================
    // RICH RESULT API IMPLEMENTATIONS
    // ========================================================================

    Result<BatteryResult> getBattery(hid_device* device_handle) override
    {
        auto start_time = std::chrono::steady_clock::now();

        // Send battery status request
        std::array<uint8_t, 2> request { 0xC9, 0x64 };

        if (auto result = writeHID(device_handle, request); !result) {
            return result.error();
        }

        // Read response (5 bytes), discarding any unrelated reports (e.g. stale 0x65 mode replies)
        constexpr int MAX_BATTERY_READ_ATTEMPTS = 5;
        std::array<uint8_t, 5> response {};
        bool got_battery_report = false;
        for (int attempt = 0; attempt < MAX_BATTERY_READ_ATTEMPTS; ++attempt) {
            response.fill(0);
            auto read_result = readHIDTimeout(device_handle, response, hsc_device_timeout);
            if (!read_result) {
                return read_result.error();
            }
            if (*read_result >= 5 && response[0] == 0x64) {
                got_battery_report = true;
                break;
            }
        }

        auto end_time = std::chrono::steady_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(
            end_time - start_time);

        if (!got_battery_report) {
            return DeviceError::timeout("Did not receive 0x64 battery report");
        }

        // Parse the Corsair battery packet
        // Packet format:
        // [0] = 100 (constant)
        // [1] = 0 (constant)
        // [2] = Battery level (0-100) with microphone flag in bit 7
        // [3] = 177 (constant)
        // [4] = Status: 0=disconnected, 1=normal, 2=low, 4/5=charging

        const uint8_t status_byte = response[4];

        // Check if device is connected
        if (status_byte == 0) {
            return DeviceError::deviceOffline("Headset not connected to wireless receiver");
        }

        // Determine status
        enum battery_status status;
        const bool is_charging = (status_byte == 4 || status_byte == 5);

        if (is_charging) {
            status = BATTERY_CHARGING;
        } else if (status_byte == 2) {
            status = BATTERY_AVAILABLE; // Low battery but still available
        } else if (status_byte == 1) {
            status = BATTERY_AVAILABLE; // Normal
        } else {
            return DeviceError::protocolError(
                std::format("Unknown status byte: {}", status_byte));
        }

        // Extract battery level (0-100%)
        uint8_t battery_byte              = response[2];
        enum microphone_status mic_status = MICROPHONE_UNKNOWN;

        // Check microphone flag (bit 7)
        static constexpr uint8_t MIC_UP_FLAG = 0x80;
        if (battery_byte & MIC_UP_FLAG) {
            mic_status = MICROPHONE_UP;
            battery_byte &= ~MIC_UP_FLAG; // Clear flag to get actual level
        }

        int level = static_cast<int>(battery_byte);

        // Build rich result
        BatteryResult result {
            .level_percent  = level,
            .status         = status,
            .mic_status     = mic_status,
            .raw_data       = std::vector<uint8_t>(response.begin(), response.end()),
            .query_duration = duration
        };

        // BONUS: Calculate additional info if charging
        if (is_charging && level < 100) {
            // Estimate time to full (rough calculation)
            // Assume ~2 hours to charge from 0 to 100%
            int remaining_percent   = 100 - level;
            result.time_to_full_min = (remaining_percent * 120) / 100;
        }

        // Estimate time to empty if discharging
        if (!is_charging && level > 0) {
            // Typical Corsair Void battery life: ~12 hours
            result.time_to_empty_min = (level * 720) / 100; // 12 hours * 60 min
        }

        return result;
    }

    Result<MicMuteStatusResult> getMicMuteStatus(hid_device* device_handle) override
    {
        // Flipping the boom up mutes the mic, and the battery report carries that flag
        auto battery = getBattery(device_handle);
        if (!battery) {
            return battery.error();
        }
        return MicMuteStatusResult { .muted = battery->mic_status == MICROPHONE_UP };
    }

    Result<SidetoneResult> setSidetone(hid_device* device_handle, uint8_t level) override
    {
        // Corsair uses range 200-255 internally
        constexpr uint8_t CORSAIR_MIN = 200;
        constexpr uint8_t CORSAIR_MAX = 255;

        // Map from 0-128 to 200-255
        uint8_t mapped_level = map(level, 0, 128, CORSAIR_MIN, CORSAIR_MAX);

        std::array<uint8_t, 64> data {
            0xFF, 0x0B, 0x00, 0xFF, 0x04, 0x0E, 0xFF, 0x05,
            0x01, 0x04, 0x00, mapped_level
        };

        if (auto result = sendFeatureReport(device_handle, data); !result) {
            return result.error();
        }

        return SidetoneResult {
            .current_level = level,
            .min_level     = 0,
            .max_level     = 128,
            .device_min    = CORSAIR_MIN,
            .device_max    = CORSAIR_MAX
        };
    }

    Result<LightsResult> setLights(hid_device* device_handle, bool on) override
    {
        // HS70 models have no RGB earcups and are not confirmed to use the LP55231 layout;
        // keep the legacy 0xC8 command for them.
        const uint16_t pid = getMatchedProductId();
        if (pid == PID_HS70_WIRELESS || pid == PID_HS70_PRO) {
            std::array<uint8_t, 3> data { 0xC8, static_cast<uint8_t>(on ? 0x00 : 0x01), 0x00 };
            if (auto result = writeHID(device_handle, data); !result) {
                return result.error();
            }
            return LightsResult {
                .enabled = on
            };
        }

        // Query current mode via report 0x65 (mirrors 0xC8: 0x00 = hardware mode, 0x01 = software mode)
        constexpr int MODE_QUERY_TIMEOUT_MS  = 200;
        constexpr int MAX_MODE_READ_ATTEMPTS = 3;
        constexpr auto HW_MODE_SETTLE_DELAY  = std::chrono::milliseconds(400);

        std::array<uint8_t, 2> mode_request { 0xC9, 0x65 };
        if (auto result = writeHID(device_handle, mode_request); !result) {
            return result.error();
        }

        bool need_hw_mode = true;
        std::array<uint8_t, 8> mode_response {};
        for (int attempt = 0; attempt < MAX_MODE_READ_ATTEMPTS; ++attempt) {
            mode_response.fill(0);
            auto read_result = readHIDTimeout(device_handle, mode_response, MODE_QUERY_TIMEOUT_MS);
            if (!read_result) {
                if (read_result.error().code == DeviceError::Code::Timeout) {
                    break;
                }
                return read_result.error();
            }
            if (*read_result >= 1 && mode_response[0] == 0x65) {
                if (*read_result >= 2 && mode_response[1] == 0x00) {
                    need_hw_mode = false;
                }
                break;
            }
        }

        // Keep the headset in hardware mode (0xC8 0x00 0x00) so the physical mute button
        // and red microphone mute LED remain controlled by firmware. Switching to software
        // mode (0xC8 0x01 0x00) disables all LEDs (including the mic LED) and mute handling.
        if (need_hw_mode) {
            std::array<uint8_t, 3> hw_mode { 0xC8, 0x00, 0x00 };
            if (auto result = writeHID(device_handle, hw_mode); !result) {
                return result.error();
            }
            settle(HW_MODE_SETTLE_DELAY);
        }

        // Report 0xCB writes directly to the internal TI LP55231 9-channel LED driver.
        // Register 0x05 (Output On/Off Control LSB) gates channels D1..D8 (D9 is in 0x04):
        //   Earcup RGB channels: D1..D4 (bits 0..3), D7..D8 (bits 6..7)
        //   Mic/InfoMic channels: D5..D6 (bits 4..5, mask 0x30) and D9 in 0x04 (untouched)
        // Gating the outputs instead of overwriting current registers preserves the exact
        // factory power-on brightness across all Corsair Void variants.
        constexpr uint8_t LP55231_REG_OUTPUT_CTRL_LSB = 0x05;
        constexpr uint8_t LP55231_EARCUPS_OFF_MASK    = 0x30;
        constexpr uint8_t LP55231_ALL_OUTPUTS_ON_MASK = 0xFF;

        std::array<uint8_t, 20> led_data {
            0xCB, 0x01,
            LP55231_REG_OUTPUT_CTRL_LSB, on ? LP55231_ALL_OUTPUTS_ON_MASK : LP55231_EARCUPS_OFF_MASK
        };

        if (auto result = writeHID(device_handle, led_data); !result) {
            return result.error();
        }

        return LightsResult {
            .enabled = on
        };
    }

    Result<NotificationSoundResult> notificationSound(hid_device* device_handle, uint8_t sound_id) override
    {
        // Corsair Void supports sound_id 0 or 1
        std::array<uint8_t, 5> data { 0xCA, 0x02, sound_id };

        if (auto result = writeHID(device_handle, data, 3); !result) {
            return result.error();
        }

        return NotificationSoundResult { .sound_id = sound_id };
    }

    Result<CapabilityInfo> getCapabilityInfo(enum capabilities cap) override
    {
        auto info = HIDDevice::getCapabilityInfo(cap);
        if (!info)
            return info;

        // Add device-specific parameter info
        switch (cap) {
        case CAP_SIDETONE:
            info->parameter = CapabilityInfo::RangeParam {
                .min   = 0,
                .max   = 128,
                .step  = 1,
                .units = "level"
            };
            break;

        case CAP_NOTIFICATION_SOUND:
            info->parameter = CapabilityInfo::ChoiceParam {
                .choices = { "Sound 0", "Sound 1" }
            };
            break;

        case CAP_LIGHTS:
            info->parameter = CapabilityInfo::BoolParam {};
            break;

        default:
            break;
        }

        return info;
    }

protected:
    virtual void settle(std::chrono::milliseconds delay) const
    {
        std::this_thread::sleep_for(delay);
    }
};
} // namespace headsetcontrol
