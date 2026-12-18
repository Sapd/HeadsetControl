#pragma once

#include "../result_types.hpp"
#include "hid_device.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <vector>

using namespace std::string_view_literals;

namespace headsetcontrol {

/**
 * @brief HyperX Cloud III S Wireless (2.4 GHz dongle)
 *
 * Features:
 * - Battery level, voltage and charging state
 * - Sidetone (mic monitoring) on/off
 * - Inactive time (auto power-off)
 * - Equalizer (10 bands, 32 Hz to 16 kHz)
 *
 * The dongle's interface 3 has a vendor collection (usage page 0x01c0, usage 0x0001) that takes
 * 64-byte output reports with report ID 0x0c, laid out as 0c 02 03 <read 01 | write 00> 00
 * <opcode> <parameters...>. Read requests are answered with the same header and the value from
 * byte 6:
 *   02                         link: 02 headset connected, 00 headset off
 *   06                         battery: percent, then voltage in mV (u16 BE); ff when off
 *   48                         charging: 00 discharging, 01 charging; other values not seen yet
 *   0d <on>                    mic monitoring on (01) or off (00)
 *   4a <seconds, u16 BE>       auto power-off delay; 0x7ac0 is what NGENUITY sends for "never"
 *   5f <band> <gain, s16 BE>   one equalizer band, gain in hundredths of a dB; the report for
 *                              the last band (9) carries 01 at offset 9 to apply the curve
 * On first enumeration after power-up, the dongle stops forwarding the headset's replies when the
 * host asks for only the first 9 bytes of the configuration descriptor, as Linux does; only 02
 * is then answered. The usbcore quirk 03f0:02cc:r (Linux 7.2+) avoids it, after a replug.
 */
class HyperXCloud3SWireless : public HIDDevice {
public:
    static constexpr uint16_t VENDOR_HP = 0x03f0;
    static constexpr std::array<uint16_t, 1> SUPPORTED_PRODUCT_IDS {
        0x02cc // Cloud III S Wireless dongle
    };

    static constexpr int MSG_SIZE         = 64;
    static constexpr uint8_t REPORT_ID    = 0x0c;
    static constexpr uint8_t PREFIX_1     = 0x02;
    static constexpr uint8_t PREFIX_2     = 0x03;
    static constexpr uint8_t ACCESS_READ  = 0x01;
    static constexpr uint8_t ACCESS_WRITE = 0x00;
    static constexpr size_t ACCESS_INDEX  = 3;
    static constexpr size_t OPCODE_INDEX  = 5;
    static constexpr size_t PARAM_INDEX   = 6;

    static constexpr uint8_t OP_LINK          = 0x02;
    static constexpr uint8_t OP_BATTERY       = 0x06;
    static constexpr uint8_t OP_CHARGING      = 0x48;
    static constexpr uint8_t OP_SIDETONE      = 0x0d;
    static constexpr uint8_t OP_INACTIVE_TIME = 0x4a;
    static constexpr uint8_t OP_EQUALIZER     = 0x5f;

    static constexpr uint8_t LINK_CONNECTED = 0x02;
    static constexpr uint8_t CHARGING_ON    = 0x01;
    static constexpr int TIMEOUT_MS         = 1000;

    static constexpr uint16_t INACTIVE_TIME_NEVER = 0x7ac0;
    static constexpr uint8_t INACTIVE_TIME_MAX    = 90;

    static constexpr int EQUALIZER_BANDS          = 10;
    static constexpr float EQUALIZER_BAND_MIN     = -12.0f;
    static constexpr float EQUALIZER_BAND_MAX     = 12.0f;
    static constexpr float EQUALIZER_BAND_STEP    = 0.01f;
    static constexpr size_t EQUALIZER_APPLY_INDEX = 9;

    constexpr uint16_t getVendorId() const override
    {
        return VENDOR_HP;
    }

    std::vector<uint16_t> getProductIds() const override
    {
        return { SUPPORTED_PRODUCT_IDS.begin(), SUPPORTED_PRODUCT_IDS.end() };
    }

    std::string_view getDeviceName() const override
    {
        return "HyperX Cloud III S Wireless"sv;
    }

    constexpr int getCapabilities() const override
    {
        return B(CAP_BATTERY_STATUS) | B(CAP_SIDETONE) | B(CAP_INACTIVE_TIME) | B(CAP_EQUALIZER);
    }

    constexpr SidetoneMode getSidetoneMode() const override
    {
        return SidetoneMode::OnOff;
    }

    constexpr capability_detail getCapabilityDetail([[maybe_unused]] enum capabilities cap) const override
    {
        return { .usagepage = 0x01c0, .usageid = 0x0001, .interface_id = 3 };
    }

    std::optional<EqualizerInfo> getEqualizerInfo() const override
    {
        return EqualizerInfo {
            .bands_count    = EQUALIZER_BANDS,
            .bands_baseline = 0,
            .bands_step     = EQUALIZER_BAND_STEP,
            .bands_min      = static_cast<int>(EQUALIZER_BAND_MIN),
            .bands_max      = static_cast<int>(EQUALIZER_BAND_MAX)
        };
    }

    Result<BatteryResult> getBattery(hid_device* device_handle) override
    {
        const auto start = std::chrono::steady_clock::now();

        auto link = query(device_handle, OP_LINK);
        if (!link) {
            return link.error();
        }
        if ((*link)[PARAM_INDEX] != LINK_CONNECTED) {
            return DeviceError::deviceOffline("Headset not connected");
        }

        auto battery = query(device_handle, OP_BATTERY, 3);
        if (!battery) {
            return battery.error();
        }
        const int level = (*battery)[PARAM_INDEX];
        if (level > 100) {
            return DeviceError::deviceOffline("Headset not connected");
        }
        const int voltage = ((*battery)[PARAM_INDEX + 1] << 8) | (*battery)[PARAM_INDEX + 2];

        auto charging = query(device_handle, OP_CHARGING);
        if (!charging) {
            return charging.error();
        }

        return BatteryResult {
            .level_percent  = level,
            .status         = (*charging)[PARAM_INDEX] == CHARGING_ON ? BATTERY_CHARGING : BATTERY_AVAILABLE,
            .voltage_mv     = voltage,
            .raw_data       = std::vector<uint8_t> { battery->begin(), battery->end() },
            .query_duration = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start)
        };
    }

    Result<SidetoneResult> setSidetone(hid_device* device_handle, uint8_t level) override
    {
        const uint8_t on = level > 0 ? 1 : 0;
        if (auto result = writeCommand(device_handle, OP_SIDETONE, { on }); !result) {
            return result.error();
        }

        return SidetoneResult {
            .current_level = static_cast<uint8_t>(on ? 128 : 0),
            .min_level     = 0,
            .max_level     = 128,
            .device_min    = 0,
            .device_max    = 1,
            .is_muted      = on == 0,
            .device_level  = on
        };
    }

    Result<InactiveTimeResult> setInactiveTime(hid_device* device_handle, uint8_t minutes) override
    {
        if (minutes > INACTIVE_TIME_MAX) {
            return DeviceError::invalidParameter("Inactive time must be between 0 and 90 minutes");
        }
        const uint16_t seconds = minutes == 0 ? INACTIVE_TIME_NEVER : static_cast<uint16_t>(minutes * 60);
        const auto high        = static_cast<uint8_t>(seconds >> 8);
        const auto low         = static_cast<uint8_t>(seconds & 0xff);
        if (auto result = writeCommand(device_handle, OP_INACTIVE_TIME, { high, low }); !result) {
            return result.error();
        }

        return InactiveTimeResult {
            .minutes     = minutes,
            .min_minutes = 0,
            .max_minutes = INACTIVE_TIME_MAX
        };
    }

    Result<EqualizerResult> setEqualizer(hid_device* device_handle, const EqualizerSettings& settings) override
    {
        if (settings.size() != EQUALIZER_BANDS) {
            return DeviceError::invalidParameter("Device requires exactly 10 equalizer bands");
        }
        for (float gain : settings.bands) {
            if (!(gain >= EQUALIZER_BAND_MIN && gain <= EQUALIZER_BAND_MAX)) {
                return DeviceError::invalidParameter("Gain values must be between -12 and +12");
            }
        }

        for (int band = 0; band < EQUALIZER_BANDS; band++) {
            const auto centi_db = static_cast<int16_t>(std::lround(settings.bands[band] * 100.0f));
            const auto raw      = static_cast<uint16_t>(centi_db);
            auto request        = makeRequest(OP_EQUALIZER,
                       { static_cast<uint8_t>(band), static_cast<uint8_t>(raw >> 8), static_cast<uint8_t>(raw & 0xff) });
            if (band == EQUALIZER_BANDS - 1) {
                request[EQUALIZER_APPLY_INDEX] = 0x01;
            }
            if (auto result = writeHID(device_handle, request); !result) {
                return result.error();
            }
        }

        return EqualizerResult {};
    }

    static std::array<uint8_t, MSG_SIZE> makeRequest(uint8_t opcode, std::initializer_list<uint8_t> params)
    {
        std::array<uint8_t, MSG_SIZE> request { REPORT_ID, PREFIX_1, PREFIX_2, ACCESS_WRITE, 0x00, opcode };
        std::copy(params.begin(), params.end(), request.begin() + PARAM_INDEX);
        return request;
    }

private:
    Result<std::array<uint8_t, MSG_SIZE>> query(hid_device* device_handle, uint8_t opcode, size_t value_size = 1) const
    {
        auto request          = makeRequest(opcode, {});
        request[ACCESS_INDEX] = ACCESS_READ;
        if (auto result = writeHID(device_handle, request); !result) {
            return result.error();
        }

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(TIMEOUT_MS);
        while (true) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
            std::array<uint8_t, MSG_SIZE> response {};
            auto read = left > 0 ? readHIDTimeout(device_handle, response, static_cast<int>(left)) : Result<size_t> { DeviceError::timeout() };
            if (!read && read.error().code == DeviceError::Code::Timeout) {
                return DeviceError::timeout("No reply from the dongle; on Linux, see the usbcore quirk 03f0:02cc:r");
            }
            if (!read) {
                return read.error();
            }
            if (*read >= PARAM_INDEX + value_size && response[0] == REPORT_ID && response[ACCESS_INDEX] == ACCESS_READ && response[OPCODE_INDEX] == opcode) {
                return response;
            }
        }
    }

    Result<void> writeCommand(hid_device* device_handle, uint8_t opcode, std::initializer_list<uint8_t> params) const
    {
        auto request = makeRequest(opcode, params);
        if (auto result = writeHID(device_handle, request); !result) {
            return result.error();
        }
        return {};
    }
};
} // namespace headsetcontrol
