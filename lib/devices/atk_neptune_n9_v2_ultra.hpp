#pragma once

#include "../result_types.hpp"
#include "hid_device.hpp"
#include <array>
#include <chrono>
#include <cstdint>
#include <format>
#include <string_view>
#include <vector>

using namespace std::string_view_literals;

namespace headsetcontrol {

/**
 * @brief ATK Neptune N9 V2 Ultra Wireless Gaming Headset
 *
 * Features:
 * - Battery status (level and charging state)
 *
 * Uses the same Actions/vendor HID framing as the MCHOSE X9/V9 Pro on the
 * 2.4GHz dongle (373b:12d6, "Actions ATK N9V2 Ultra dongle"). The vendor
 * collection with usage page 0xff90 carries a 64-byte report 0x55 in both
 * directions:
 *
 *   request:  55 65 01 00 ...
 *   response: 55 65 VV SS ...
 *
 * Verified on Linux with the real dongle against ATK HUB:
 * - Discharging at 90%:  55 65 5a 02 01 00 00 02 00 04 00 00 01 08 00 00 ...
 * - Charging at 100%:    55 65 64 03 01 00 00 02 00 04 00 00 01 08 00 00 03 ...
 * - Unplugged at 100%:   55 65 64 02 01 00 00 02 00 04 00 00 01 08 00 00 03 ...
 * - Headset powered off: no reply (timeout)
 *
 * Byte 2 (VV) is the battery percentage (0-100); byte 3 (SS) is 0x02 when
 * discharging and 0x03 while charging.
 */
class AtkNeptuneN9V2Ultra : public HIDDevice {
public:
    static constexpr uint16_t VENDOR_ATK = 0x373b;
    static constexpr std::array<uint16_t, 1> SUPPORTED_PRODUCT_IDS { 0x12d6 };

    static constexpr uint16_t USAGE_PAGE_STATUS  = 0xff90;
    static constexpr uint16_t USAGE_ID_STATUS    = 0x01;
    static constexpr uint8_t REPORT_ID_STATUS    = 0x55;
    static constexpr uint8_t MSG_TYPE_VALUE      = 0x65;
    static constexpr uint8_t QUERY_BATTERY       = 0x01;
    static constexpr uint8_t STATUS_DISCHARGING  = 0x02;
    static constexpr uint8_t STATUS_CHARGING     = 0x03;
    static constexpr uint8_t BATTERY_MAX_PERCENT = 100;
    static constexpr size_t REPORT_LENGTH        = 64;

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
        return B(CAP_BATTERY_STATUS);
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
                return DeviceError::timeout("No battery reply from the dongle");
            }

            const auto timeout_ms = std::chrono::ceil<std::chrono::milliseconds>(remaining);
            auto read_result      = readHIDTimeout(device_handle, response, static_cast<int>(timeout_ms.count()));
            if (!read_result) {
                return read_result.error();
            }

            if (*read_result < 4 || response[0] != REPORT_ID_STATUS || response[1] != MSG_TYPE_VALUE) {
                continue; // Heartbeat or other unrelated telemetry; keep waiting
            }

            enum battery_status status = BATTERY_UNAVAILABLE;
            if (response[3] == STATUS_DISCHARGING) {
                status = BATTERY_AVAILABLE;
            } else if (response[3] == STATUS_CHARGING) {
                status = BATTERY_CHARGING;
            } else {
                continue; // Unrelated telemetry field; keep waiting
            }

            if (response[2] > BATTERY_MAX_PERCENT) {
                return DeviceError::protocolError(
                    std::format("Invalid battery level: {}%", response[2]));
            }

            return BatteryResult {
                .level_percent = response[2],
                .status        = status,
                .raw_data      = std::vector<uint8_t> { response.begin(), response.end() }
            };
        }
    }
};

} // namespace headsetcontrol
