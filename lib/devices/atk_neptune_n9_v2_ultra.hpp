#pragma once

#include "../result_types.hpp"
#include "hid_device.hpp"
#include <array>
#include <chrono>
#include <cstdint>
#include <format>
#include <optional>
#include <string_view>
#include <vector>

using namespace std::string_view_literals;

namespace headsetcontrol {

/**
 * @brief ATK Neptune N9 V2 Ultra Wireless Gaming Headset
 *
 * Features:
 * - Battery status (level and charging state)
 * - Sidetone ("Microphone Monitor", off + 4 levels)
 * - Inactive time ("Auto Power Off": 15, 20, 30, 60 min, or never)
 * - Equalizer presets ("Music", "Game", "Custom", readable)
 *
 * Communicates over the vendor collection with usage page 0xff90 on the 2.4GHz
 * dongle (373b:12d6, "Actions ATK N9V2 Ultra dongle"), which carries 64-byte
 * report 0x55 in both directions:
 *
 * - Status query:     55 65 01 00 ...
 *   Status reply:     55 65 <battery%> <charge_state> <eq_preset> 00 00 <auto_off> <sidetone_en> <sidetone_lvl> ...
 *                     charge_state: 0x02 = discharging, 0x03 = charging
 *                     eq_preset:    0x00 = Music, 0x01 = Game, 0x02 = Custom
 *                     auto_off:     0x01 = 15m, 0x02 = 20m, 0x04 = 30m, 0x09 = 60m, 0xff = never
 * - Sidetone write:   55 07 01 <enable:0|1> <level:0..4> 00 ...
 *                     Note: sidetone is not marked readable because the headset firmware
 *                     reports byte[9] = 0x00 for levels 1 and 3, 0x03 for level 2, and
 *                     0x04 for level 4 in the 0x65 status packet.
 * - Auto-off write:   55 23 01 <code:0x01|0x02|0x04|0x09|0xff> 00 ...
 * - EQ preset write:  55 21 01 <preset:0..2> 00 ...
 *
 * Verified on Linux and Windows with the real dongle against ATK HUB WebHID:
 * - Discharging at 90%:  55 65 5a 02 01 00 00 02 00 04 00 00 01 08 00 00 ...
 * - Charging at 100%:    55 65 64 03 01 00 00 02 00 04 00 00 01 08 00 00 03 ...
 * - Unplugged at 100%:   55 65 64 02 01 00 00 02 00 04 00 00 01 08 00 00 03 ...
 * - Headset powered off: no reply (timeout)
 */
class AtkNeptuneN9V2Ultra : public HIDDevice {
public:
    static constexpr uint16_t VENDOR_ATK = 0x373b;
    static constexpr std::array<uint16_t, 1> SUPPORTED_PRODUCT_IDS { 0x12d6 };

    static constexpr uint16_t USAGE_PAGE_STATUS = 0xff90;
    static constexpr uint16_t USAGE_ID_STATUS   = 0x01;
    static constexpr uint8_t REPORT_ID_STATUS   = 0x55;
    static constexpr size_t REPORT_LENGTH       = 64;
    static constexpr size_t MIN_STATUS_LENGTH   = 5;

    static constexpr uint8_t CMD_SIDETONE   = 0x07;
    static constexpr uint8_t CMD_EQ_PRESET  = 0x21;
    static constexpr uint8_t CMD_AUTO_OFF   = 0x23;
    static constexpr uint8_t MSG_TYPE_VALUE = 0x65;
    static constexpr uint8_t SUBCMD_DEFAULT = 0x01;
    static constexpr uint8_t QUERY_BATTERY  = 0x01;

    static constexpr uint8_t STATUS_DISCHARGING  = 0x02;
    static constexpr uint8_t STATUS_CHARGING     = 0x03;
    static constexpr uint8_t BATTERY_MAX_PERCENT = 100;

    static constexpr uint8_t SIDETONE_API_MAX    = 128;
    static constexpr uint8_t SIDETONE_DEVICE_MAX = 4;

    static constexpr uint8_t INACTIVE_CODE_15_MIN = 0x01;
    static constexpr uint8_t INACTIVE_CODE_20_MIN = 0x02;
    static constexpr uint8_t INACTIVE_CODE_30_MIN = 0x04;
    static constexpr uint8_t INACTIVE_CODE_60_MIN = 0x09;
    static constexpr uint8_t INACTIVE_CODE_NEVER  = 0xff;
    static constexpr uint8_t INACTIVE_MAX_MINUTES = 60;

    static constexpr uint8_t EQUALIZER_PRESETS_COUNT = 3;

    constexpr uint16_t getVendorId() const override
    {
        return VENDOR_ATK;
    }

    std::vector<uint16_t> getProductIds() const override
    {
        return { SUPPORTED_PRODUCT_IDS.begin(), SUPPORTED_PRODUCT_IDS.end() };
    }

    std::string_view getDeviceName() const override
    {
        return "ATK Neptune N9 V2 Ultra"sv;
    }

    constexpr int getCapabilities() const override
    {
        return B(CAP_BATTERY_STATUS) | B(CAP_SIDETONE) | B(CAP_INACTIVE_TIME) | B(CAP_EQUALIZER_PRESET);
    }

    constexpr int getReadableCapabilities() const override
    {
        return B(CAP_EQUALIZER_PRESET);
    }

    constexpr SidetoneMode getSidetoneMode() const override
    {
        return SidetoneMode::Levels;
    }

    uint8_t getEqualizerPresetsCount() const override
    {
        return EQUALIZER_PRESETS_COUNT;
    }

    std::optional<EqualizerPresets> getEqualizerPresets() const override
    {
        EqualizerPresets presets;
        presets.presets = {
            { "Music", {} },
            { "Game", {} },
            { "Custom", {} }
        };
        return presets;
    }

    constexpr uint8_t getSupportedPlatforms() const override
    {
        // Untested on macOS: the dongle exposes multiple top-level HID
        // collections on interface 0 and macOS opens only the first enumerated
        // one, which is not the 0xff90 collection carrying report 0x55.
        return PLATFORM_LINUX | PLATFORM_WINDOWS;
    }

    // On Windows every collection of this dongle shares interface 0, so the
    // usage page selects the right one; on Linux the whole HID interface is
    // opened as a single node and the report id disambiguates.
    constexpr capability_detail getCapabilityDetail([[maybe_unused]] enum capabilities cap) const override
    {
        return { .usagepage = USAGE_PAGE_STATUS, .usageid = USAGE_ID_STATUS, .interface_id = 0 };
    }

    Result<BatteryResult> getBattery(hid_device* device_handle) override
    {
        auto status_reply = readStatus(device_handle);
        if (!status_reply) {
            return status_reply.error();
        }

        const auto& response = *status_reply;
        if (response[2] > BATTERY_MAX_PERCENT) {
            return DeviceError::protocolError(
                std::format("Invalid battery level: {}%", response[2]));
        }

        const enum battery_status status = response[3] == STATUS_CHARGING
            ? BATTERY_CHARGING
            : BATTERY_AVAILABLE;

        return BatteryResult {
            .level_percent = response[2],
            .status        = status,
            .raw_data      = std::vector<uint8_t> { response.begin(), response.end() }
        };
    }

    Result<SidetoneResult> setSidetone(hid_device* device_handle, uint8_t level) override
    {
        if (level > SIDETONE_API_MAX) {
            return DeviceError::invalidParameter("Sidetone level must be between 0 and 128");
        }

        const bool enabled         = level > 0;
        const uint8_t device_level = enabled
            ? static_cast<uint8_t>(1 + ((level - 1) * SIDETONE_DEVICE_MAX) / SIDETONE_API_MAX)
            : 0;

        std::array<uint8_t, REPORT_LENGTH> request {};
        request[0] = REPORT_ID_STATUS;
        request[1] = CMD_SIDETONE;
        request[2] = SUBCMD_DEFAULT;
        request[3] = enabled ? 0x01 : 0x00;
        request[4] = device_level;

        if (auto result = writeHID(device_handle, request); !result) {
            return result.error();
        }

        return SidetoneResult {
            .current_level = level,
            .min_level     = 0,
            .max_level     = SIDETONE_API_MAX,
            .device_min    = 0,
            .device_max    = SIDETONE_DEVICE_MAX,
            .is_muted      = !enabled,
            .device_level  = device_level
        };
    }

    Result<InactiveTimeResult> setInactiveTime(hid_device* device_handle, uint8_t minutes) override
    {
        // ATK HUB offers 15, 20, 30, 60 minutes, or Never (0). Round positive
        // inputs up to the next supported step, clamping anything above 60 to 60.
        uint8_t code            = INACTIVE_CODE_NEVER;
        uint8_t applied_minutes = 0;
        if (minutes > 0 && minutes <= 15) {
            code            = INACTIVE_CODE_15_MIN;
            applied_minutes = 15;
        } else if (minutes > 15 && minutes <= 20) {
            code            = INACTIVE_CODE_20_MIN;
            applied_minutes = 20;
        } else if (minutes > 20 && minutes <= 30) {
            code            = INACTIVE_CODE_30_MIN;
            applied_minutes = 30;
        } else if (minutes > 30) {
            code            = INACTIVE_CODE_60_MIN;
            applied_minutes = 60;
        }

        std::array<uint8_t, REPORT_LENGTH> request {};
        request[0] = REPORT_ID_STATUS;
        request[1] = CMD_AUTO_OFF;
        request[2] = SUBCMD_DEFAULT;
        request[3] = code;

        if (auto result = writeHID(device_handle, request); !result) {
            return result.error();
        }

        return InactiveTimeResult {
            .minutes     = applied_minutes,
            .min_minutes = 0,
            .max_minutes = INACTIVE_MAX_MINUTES
        };
    }

    Result<EqualizerPresetResult> setEqualizerPreset(hid_device* device_handle, uint8_t preset) override
    {
        if (preset >= EQUALIZER_PRESETS_COUNT) {
            return DeviceError::invalidParameter("Device only supports equalizer presets 0-2");
        }

        std::array<uint8_t, REPORT_LENGTH> request {};
        request[0] = REPORT_ID_STATUS;
        request[1] = CMD_EQ_PRESET;
        request[2] = SUBCMD_DEFAULT;
        request[3] = preset;

        if (auto result = writeHID(device_handle, request); !result) {
            return result.error();
        }

        return EqualizerPresetResult {
            .preset        = preset,
            .total_presets = EQUALIZER_PRESETS_COUNT
        };
    }

    Result<EqualizerPresetResult> getEqualizerPreset(hid_device* device_handle) override
    {
        auto status_reply = readStatus(device_handle);
        if (!status_reply) {
            return status_reply.error();
        }

        const uint8_t preset = (*status_reply)[4];
        if (preset >= EQUALIZER_PRESETS_COUNT) {
            return DeviceError::protocolError(
                std::format("Unknown equalizer preset: {}", preset));
        }

        return EqualizerPresetResult {
            .preset        = preset,
            .total_presets = EQUALIZER_PRESETS_COUNT
        };
    }

private:
    Result<std::array<uint8_t, REPORT_LENGTH>> readStatus(hid_device* device_handle) const
    {
        std::array<uint8_t, REPORT_LENGTH> request {};
        request[0] = REPORT_ID_STATUS;
        request[1] = MSG_TYPE_VALUE;
        request[2] = QUERY_BATTERY;

        if (auto result = writeHID(device_handle, request); !result) {
            return result.error();
        }

        using clock         = std::chrono::steady_clock;
        const auto deadline = clock::now() + std::chrono::milliseconds { hsc_device_timeout };
        std::array<uint8_t, REPORT_LENGTH> response {};

        while (true) {
            const auto remaining = deadline - clock::now();
            if (remaining <= clock::duration::zero()) {
                return DeviceError::timeout("No status reply from the dongle");
            }

            const auto timeout_ms = std::chrono::ceil<std::chrono::milliseconds>(remaining);
            auto read_result      = readHIDTimeout(device_handle, response, static_cast<int>(timeout_ms.count()));
            if (!read_result) {
                return read_result.error();
            }

            if (*read_result < MIN_STATUS_LENGTH || response[0] != REPORT_ID_STATUS || response[1] != MSG_TYPE_VALUE) {
                continue; // Heartbeat or other unrelated telemetry; keep waiting
            }

            if (response[3] != STATUS_DISCHARGING && response[3] != STATUS_CHARGING) {
                continue; // Unrelated telemetry field; keep waiting
            }

            return response;
        }
    }
};

} // namespace headsetcontrol
